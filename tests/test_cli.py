import csv
import json
import os
from pathlib import Path
import plistlib
import signal
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]
CLI = ROOT / "build/fixture-cli"
FIXTURE = ROOT / "tests/fixtures/ipad4.plist"


class BatteryCLI(unittest.TestCase):
    def command(self, *args, path=FIXTURE, check=True):
        return subprocess.run([CLI, *args], env=dict(os.environ, IPADCHARGE_FIXTURE=str(path)),
                              capture_output=True, text=True, check=check, timeout=4)

    def fixture(self, props, *args):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "test.plist"
            path.write_bytes(plistlib.dumps(props))
            return self.command(*args, path=path).stdout

    def status(self, props):
        return json.loads(self.fixture(props, "status", "--json"))

    def test_sample(self):
        result = json.loads(self.command("status", "--json").stdout)
        expected = dict(
            schema_version=2, read_time_unix_s=1700000000, driver_update_time_raw=None,
            charge_percent=None, charge_source=None,
            health_percent=result["health_percent"], temperature_c=30.1, voltage_mv=3808,
            instant_current_ma=795, is_charging=True, external_connected=True,
            external_charge_capable=True, fully_charged=None)
        self.assertEqual({k: result[k] for k in expected}, expected)
        self.assertEqual(result["battery_data_soc_percent"], 8)
        self.assertAlmostEqual(result["raw_capacity_percent"], 66700/8105)
        self.assertIsNone(result["reported_capacity_percent"])
        self.assertAlmostEqual(result["health_percent"], 8200 / 11560 * 100)
        for key in ("is_charging", "external_connected", "external_charge_capable"):
            self.assertIs(result[key], True)
        text = self.command("status").stdout
        for label in ("3.808 V", "+795 mA", "30.10 °C", "8%"):
            self.assertIn(label, text)

    def test_read_only_info_and_privacy(self):
        props = plistlib.loads(FIXTURE.read_bytes())
        props.update(SerialNumber="SECRET1", CFBundleIdentifier="com.example.charger",
                     AdapterDetails=dict(SerialNumber="SECRET2", Watts=12, Voltage=5000))
        info = self.fixture(props, "info")
        for item in ("AppleARMPMUCharger", "iPad3,5", "com.example.charger", "8200 mAh",
                     "8105 mAh", "11560 mAh", "467", "3150", "12 W", "5000 mV"):
            self.assertIn(item, info)
        self.assertNotIn("SECRET", info)

    def test_missing_and_invalid(self):
        missing = self.status({})
        for key, value in missing.items():
            if key not in ("schema_version", "read_time_unix_s", "snapshot_sequence", "iops_return_code"):
                self.assertIsNone(value, key)
        bad = dict(BatteryData="unexpected", Temperature=True, Voltage=-1, InstantAmperage=70000,
                   ExternalConnected="false", IsCharging=2, FullyCharged=1.5,
                   MaxCapacity=0, CurrentCapacity=40, AppleRawMaxCapacity=10,
                   AppleRawCurrentCapacity=11, UpdateTime=-1, DesignCapacity=0)
        invalid = self.status(bad)
        for key, value in invalid.items():
            if key not in ("raw_max_capacity_mah", "raw_current_capacity_mah", "current_capacity_mah"):
                self.assertEqual(value, missing[key], key)
        self.assertEqual(invalid["raw_current_capacity_mah"], 11)
        self.assertEqual(invalid["raw_max_capacity_mah"], 10)

    def test_capacity_sources(self):
        props = dict(BatteryData=dict(StateOfCharge=101), AppleRawCurrentCapacity=50,
                     AppleRawMaxCapacity=80, CurrentCapacity=55, MaxCapacity=100)
        result = self.status(props)
        self.assertEqual((result["charge_percent"], result["charge_source"]), (55, "reported_capacity_ratio"))
        self.assertEqual(result["raw_capacity_percent"], 62.5)
        props.update(FixtureRemaining=54)
        result = self.status(props)
        self.assertEqual((result["charge_percent"], result["charge_source"]), (54, "IOPSGetPercentRemaining"))
        self.assertEqual(result["iops_minus_reported_pp"], -1)
        self.assertEqual(result["display_minus_raw_pp"], -8.5)
        del props["CurrentCapacity"], props["FixtureRemaining"]
        props["BatteryData"]["StateOfCharge"] = 0
        result = self.status(props)
        self.assertIsNone(result["charge_percent"])
        self.assertIsNone(result["charge_source"])
        self.assertEqual(result["battery_data_soc_percent"], 0)
        self.assertEqual(result["raw_capacity_percent"], 62.5)

    def test_discharge_and_driver_timestamp(self):
        for current in (-795, 2**32 - 795):
            result = self.status(dict(InstantAmperage=current, ExternalConnected=False,
                                      IsCharging=0, UpdateTime=1699999000))
            self.assertEqual(result["instant_current_ma"], -795)
            self.assertIs(result["external_connected"], False)
            self.assertIs(result["is_charging"], False)
            self.assertEqual(result["driver_update_time_raw"], 1699999000)

    def test_disagreement_and_snapshot_age(self):
        props = dict(UpdateTime=1699999998, AbsoluteCapacity=1971, BatteryData=dict(StateOfCharge=8),
                     AppleRawCurrentCapacity=1312, AppleRawMaxCapacity=8105,
                     CurrentCapacity=1394, MaxCapacity=8200)
        a = self.status(props)
        self.assertEqual(a["charge_percent"], 17)
        self.assertEqual(a["battery_data_soc_percent"], 8)
        self.assertEqual(a["absolute_capacity_raw"], 1971)
        self.assertEqual(a["driver_snapshot_age_s"], 2)
        self.assertAlmostEqual(a["raw_capacity_percent"], 131200 / 8105, places=6)
        self.assertEqual(a["reported_capacity_percent"], 17)
        props.update(UpdateTime=1699999999, AppleRawCurrentCapacity=1350)
        b = self.status(props)
        self.assertGreater(b["raw_capacity_percent"], a["raw_capacity_percent"])
        self.assertEqual(b["battery_data_soc_percent"], 8)
        self.assertEqual(self.status(dict(UpdateTime=1699999000))["driver_snapshot_age_s"], 1000)
        future = self.status(dict(UpdateTime=1700000001))
        self.assertIsNone(future["driver_snapshot_age_s"])
        self.assertEqual(future["driver_update_time_raw"], 1700000001)
        self.assertEqual(future["snapshot_sequence"], "future")

    def test_iops_internal_description(self):
        source = {"Type": "InternalBattery", "Current Capacity": 420, "Max Capacity": 1000}
        def reading(source):
            return self.status(dict(FixtureIOPS=source))["iops_internal_percent"]
        self.assertEqual(reading(source), 42)
        self.assertIsNone(reading(dict(source, Type="UPS")))
        for changes in ({"Is Present": False}, {"Max Capacity": 0}, {"Current Capacity": "42"},
                        {"Current Capacity": 1001}):
            self.assertIsNone(reading({**source, **changes}))
        del source["Type"]
        self.assertIsNone(reading(source))
        self.assertEqual(reading({**source, "Transport Type": "Internal"}), 42)

    def test_direct_iops_success_and_failure(self):
        self.assertIsNone(self.status({})["iops_remaining_percent"])
        for value in (0, 17, 100):
            self.assertEqual(self.status(dict(FixtureRemaining=value))["iops_remaining_percent"], value)
        for value in (-1, 101):
            self.assertIsNone(self.status(dict(FixtureRemaining=value))["iops_remaining_percent"])

    def test_partial_iops_and_constant_display(self):
        props = dict(BatteryData=dict(StateOfCharge=8), CurrentCapacity=19, MaxCapacity=100,
                     AppleRawCurrentCapacity=1529, AppleRawMaxCapacity=8105, FixtureRemaining=19,
                     UpdateTime=1699999976)
        a = self.status(props)
        b = self.status(dict(props, UpdateTime=1699999998, AppleRawCurrentCapacity=1533))
        self.assertEqual(a["charge_percent"], b["charge_percent"])
        self.assertNotEqual(a["raw_capacity_percent"], b["raw_capacity_percent"])
        self.assertEqual((b["driver_snapshot_age_s"], b["iops_minus_reported_pp"]), (2, 0))
        self.assertEqual(b["iops_return_code"], 0)
        failed = self.status(dict(props, FixtureRemaining="query error"))
        self.assertNotEqual(failed["iops_return_code"], 0)
        self.assertEqual(failed["charge_source"], "reported_capacity_ratio")
        self.assertIsNone(failed["iops_minus_reported_pp"])

    def test_watch_csv(self):
        # Wait for two flushed records. A second fresh query of the fixture
        # has the same driver timestamp and must still produce a complete row.
        props = dict(UpdateTime=1699999999, ExternalConnected=False, IsCharging=False,
                     InstantAmperage=2**32-523, FixtureRemaining=19)
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "battery.plist"
            path.write_bytes(plistlib.dumps(props))
            env = dict(os.environ, IPADCHARGE_FIXTURE=str(path))
            args = [CLI, "watch", "--csv", "--interval", "1"]
            with tempfile.TemporaryFile() as log, subprocess.Popen(args, env=env, stdout=log) as proc:
                import time
                try:
                    def records(count):
                        deadline = time.monotonic() + 4
                        while time.monotonic() < deadline:
                            data = os.pread(log.fileno(), 16384, 0).decode()
                            rows = list(csv.DictReader(data.splitlines()))
                            if len(rows) >= count: return rows
                            time.sleep(.05)
                        self.fail("Timed out reading CSV rows")
                    rows = records(2)
                    self.assertEqual([r["snapshot_sequence"] for r in rows[:2]], ["first", "repeated"])
                    for count, stamp, state in [(3, 1700000000, "advanced"), (4, 1699999995, "regressed")]:
                        replacement = path.with_suffix(".new")
                        replacement.write_bytes(plistlib.dumps(dict(props, UpdateTime=stamp)))
                        replacement.replace(path)
                        self.assertEqual(records(count)[count-1]["snapshot_sequence"], state)
                    proc.send_signal(signal.SIGINT)
                    self.assertEqual(proc.wait(timeout=2), 0)
                finally:
                    if proc.poll() is None: proc.kill()
        expected = self.status(props)
        for row in rows[:2]:
            self.assertEqual(set(row), set(expected))
            self.assertEqual(row["instant_current_ma"], "-523")
            self.assertEqual(row["external_connected"], "false")
            for key, value in expected.items():
                if key == "snapshot_sequence": continue
                if value is None: self.assertEqual(row[key], "")
                elif isinstance(value, bool): self.assertEqual(row[key], str(value).lower())
                elif isinstance(value, str): self.assertEqual(row[key], value)
                else: self.assertEqual(float(row[key]), value)

    def test_usage_and_service_errors(self):
        self.assertIn("0.3.0", self.command("--version").stdout)
        self.assertIn("watch", self.command("--help").stdout)
        for args in ([], ["unexpected"], ["info", "extra"], ["status", "--JSON"],
                     ["watch", "--csv", "--csv"], ["watch", "--csv", "--interval"],
                     ["watch", "--interval", "3", "--interval", "2"],
                     *[["watch", "--interval", v] for v in ("0", "-2", "1.5", "86401", " 5", "")]):
            self.assertEqual(self.command(*args, check=False).returncode, 2)
        error = self.command("status", "--json", path="/nonexistent/fixture", check=False)
        self.assertEqual((error.returncode, error.stdout), (1, ""))

    def test_watch_interrupt(self):
        import selectors
        for args in (["watch"], ["watch", "--interval", "86400"]):
            with subprocess.Popen([CLI, *args], env=dict(os.environ, IPADCHARGE_FIXTURE=str(FIXTURE)),
                                  stdout=subprocess.PIPE) as proc:
                try:
                    with selectors.DefaultSelector() as sel:
                        sel.register(proc.stdout, selectors.EVENT_READ)
                        self.assertTrue(sel.select(4), "first sample timed out")
                    self.assertIn(b"iPadCharge", proc.stdout.readline())
                    proc.send_signal(signal.SIGINT)
                    remaining, _ = proc.communicate(timeout=2)
                    self.assertEqual(proc.returncode, 0)
                finally:
                    if proc.poll() is None:
                        proc.kill()


if __name__ == "__main__":
    unittest.main(verbosity=2)
