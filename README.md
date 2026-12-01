# iPadCharge

iPadCharge is a native battery monitor for the fourth-generation cellular iPad (iPad3,5) on iOS 10.3.4. Version 0.3.0 is signed, installed and validated on the target. It displays the iOS power-source percentage and falls back to the reported registry capacity ratio. Raw capacity and the nested gauge value remain available for diagnostics. The installed monitor provides read-only telemetry.

## Build on the Mac

From the project directory, run:

```sh
make
make inspect
make test
```

The executable is `build/ipadcharge`. The Makefile selects Xcode 27.1 for its subprocesses and uses `~/Developer/SDKs/iPhoneOS10.3.sdk`. Xcode's bundled `tapi` extracts local ARMv7 copies of three text stubs into `build/`. The binary links to the normal system framework and library install names. Tests use the macOS SDK, CoreFoundation and Python 3's standard library. `make clean` removes generated build files.

## Deploy over USB

The iPad must be connected by USB, jailbroken and running Dropbear. Keep a loopback-only forward running on the Mac during transfer and testing. Reuse the existing forward if it is already running.

```sh
iproxy 2222:22
```

For an approved upgrade, use legacy SCP (`scp -O -P 2222`) to transfer the binary to a fresh staging directory under /var/root. Keep a verified copy of the current signed executable, sign the staged copy with `ldid -S`, and test its version and JSON output before moving it to /var/root/ipadcharge. The 0.3.0 deployment retained the previous signed executable at `/var/root/ipadcharge-validation.9bw4Qq/ipadcharge-0.2.0.signed` on the iPad and `build/releases/ipadcharge-0.2.0.signed` on the Mac. A clean build from a separate source copy preserves the local recovery file.

Use an existing authorized key or enter the password at the SSH prompt. Keep device experiments under `/var/root`. The jailbreak is semi-untethered and may need reactivation after reboot.

## Run on the iPad

```sh
cd /var/root
./ipadcharge --help
./ipadcharge --version
./ipadcharge status
./ipadcharge status --json
./ipadcharge info
./ipadcharge probe
./ipadcharge assertions
./ipadcharge watch
./ipadcharge watch --interval 5
./ipadcharge watch --csv --interval 10
```

Watch prints immediately and sleeps between samples. The default interval is 30 seconds. It accepts whole seconds from 1 through 86400. Ctrl+C and SIGTERM end the watch. Exit code 0 means success, 1 indicates a read or runtime failure, and 2 means invalid arguments. Missing individual properties produce a partial sample. A failed service lookup or registry read produces an error on stderr and no JSON sample.

To keep the log on the Mac, run the following in a Mac terminal. SSH streams stdout to a local file. CSV emits one header and flushes one record per successful sample. Missing measurements have empty cells. Flags use true or false. Repeated driver snapshots preserve their original update timestamp.

```sh
ssh -p 2222 root@127.0.0.1 '/var/root/ipadcharge watch --interval 10 --csv' > charging.csv
```

## Interpret the readings

`status --json` emits one object followed by a newline. Version 0.3.0 uses schema 2 for both JSON and CSV. Version 0.2.0 emits schema 1. Each successful sample includes all keys. Measurement numbers, flags and the source string can be null. Consumers should allow additional keys.

| Key | Meaning |
| --- | --- |
| `schema_version` | Integer, currently 2 |
| `read_time_unix_s` | Time the utility read the registry, in Unix seconds |
| `driver_update_time_raw` | Original driver UpdateTime. On this target it tracked Unix seconds during ordinary charging and discharging |
| `driver_snapshot_age_s` | Sample time minus driver UpdateTime. A missing or future timestamp yields null. This measures the age of the registry snapshot as a whole |
| `battery_data_soc_percent` | Nested BatteryData.StateOfCharge as reported |
| `raw_capacity_percent` | 100 × AppleRawCurrentCapacity / AppleRawMaxCapacity |
| `reported_capacity_percent` | 100 × CurrentCapacity / MaxCapacity |
| `raw_current_capacity_mah`, `raw_max_capacity_mah`, `current_capacity_mah`, `max_capacity_mah` | Inputs to the two ratios. A missing or inconsistent pair leaves its percentage unavailable |
| `absolute_capacity_raw` | AbsoluteCapacity in original driver units. Its normalization is unverified |
| `iops_remaining_percent` | IOPSGetPercentRemaining on success, within 0–100 |
| `iops_internal_percent` | Current Capacity divided by Max Capacity × 100 in the internal power-source description |
| `charge_percent`, `charge_source` | Display percentage. On a successful direct IOPS query the source is `IOPSGetPercentRemaining`. Otherwise the monitor uses `reported_capacity_ratio`. Both are null if neither is usable |
| `iops_return_code` | Direct percentage query result, encoded as an unsigned 32-bit integer. Zero means success. Null means the function was unavailable. Range validation still applies to the returned percent |
| `snapshot_sequence` | Driver UpdateTime relative to the previous watch row. Values are `first`, `advanced`, `repeated`, `regressed`, `future`, or `unknown`. A single status read with a usable timestamp reports `single`. A missing timestamp or one ahead of the sample clock resets the comparison |
| `iops_minus_reported_pp`, `display_minus_raw_pp` | Signed differences in percentage points. Null denotes a missing input. A fallback to the registry leaves the direct-system comparison null if the IOPS reading is unavailable |
| `health_percent` | 100 × reported MaxCapacity / DesignCapacity |
| `temperature_c` | Registry Temperature divided by 100 |
| `voltage_mv`, `instant_current_ma` | Voltage and signed instant battery current. Human output converts voltage to volts |
| `is_charging`, `external_connected`, `external_charge_capable`, `fully_charged` | Independent nullable booleans from the charger |

**Migration from schema 1.** Clients that used `charge_percent` as a nested gauge reading should use `battery_data_soc_percent`. Clients comparing historical logs should partition on `schema_version` and read CSV fields by name. In schema 1 the chosen charge could come from the nested field or raw ratio. Schema 2 reserves the selected percentage for display. The higher-resolution raw ratio has its own field in both versions.

**Freshness and agreement.** Use snapshot age and progression together with source behavior. Multiple polls inside a driver update interval can return the same timestamp. Integer display charge can remain steady while raw capacity moves. Even an advancing timestamp cannot establish when the nested dictionary last refreshed. Use the two differences to quantify disagreement without classifying a nonzero difference as staleness. [Physical comparisons and measurement logs](RESEARCH.md)

Registry and IOPS reads are successive queries. Each IOPS result is optional. The program checks the direct query return code and the internal battery description independently. A failed registry read ends watch. A valid disconnected sample is displayed normally.

`info` displays reported and raw capacities separately. It prints only recognized numeric adapter ratings and omits serial numbers. The driver bundle identifier and adapter details may be unavailable. The age and condition of the original 2013 battery limit what these readings can establish. Charge management alone cannot establish that unattended photo-frame use is safe.

On the target, `probe` found both charger service classes and all three assertion symbols. `assertions` lists aggregate levels from powerd. ChargeInhibit and DisableInflow both appeared at level zero. Only the copy-status API is invoked. A successful query leaves functional charge inhibition unverified.

For a separately approved lifecycle study, `make build/lifecycle` builds a standalone bench executable. The monitor and standard build/test targets never invoke the owner. The study uses one fixed idle-sleep assertion type with a 30-second powerd timeout. Its procedural controls and acceptance criteria are in the [lifecycle protocol](RESEARCH.md#benign-assertion-lifecycle-protocol).

See [the research record](RESEARCH.md) for comparison commands and [the milestone checklist](PLAN.md) for deployment status.

## Physical validation results

The recovered five-minute log includes 19 disconnected rows. After the first unplugged update, four distinct snapshots showed negative current and falling raw charge. Immediately after reconnect the first current reading was still negative. Use several driver updates to interpret a cable transition. Twenty seconds after reconnect, raw remaining and maximum each fell by 103 mAh. This paired change is consistent with a gauge estimate revision. A later charging series reached 22% while the nested state of charge remained at 18%. [Discharge and capacity evidence](RESEARCH.md#original-unplug-capture)

All CLI commands and both schema 2 formats ran on the iPad. The independent observer confirmed cleanup in four ordinary idle-sleep assertion trials. Closing the owner's SSH transport triggered an explicit release through SIGHUP. A subsequent supervised feasibility run is documented below. [Deployment results](RESEARCH.md#deployment-command-results-and-schema-2) · [Lifecycle results](RESEARCH.md#observed-lifecycle-of-the-idle-sleep-assertion)

## Supervised feasibility and host simulation

One supervised run at 63% showed a sustained drop from ordinary charging current to near zero with external power connected, followed by recovery after release. The owner released on SIGHUP at 96 seconds when the observer stopped the trial. Independent electrical verification and ChargeInhibit-specific server expiry remain open. [Trial record](RESEARCH.md#supervised-chargeinhibit-result)

Run `python3 simulation/controller.py 62 65 55 45` on the Mac to simulate four scheduled decisions. The default lower and upper thresholds are 45% and 65%, with a simulated 30-second interval. Override them with `--lower`, `--upper` and `--interval`. These provisional settings only affect the simulation. Device automation requires separate approval.

## Native iPad application

Run `make package` on the Mac. The archive is `build/iPadCharge-install.tar.gz`. After deployment approval, transfer it with the established USB SCP connection, extract in a private staging directory under /var/root and run `sh iPadCharge-install/install.sh` as root. This signs the executables and registers the UIKit home-screen application. The existing /var/root/ipadcharge monitor and rollback binary are preserved.

Open iPadCharge to view live measurements. Tap a threshold or interval to edit it. Defaults are 40%, 65% and 30 seconds. The upper threshold requests inhibition and the lower threshold releases it. The two-column statistics display and grouped controls adapt to orientation. The charging flag and signed current describe observations. Controller status reflects the owner's heartbeat and assertion checks.

### Everyday operation and signing

Reopen iPadCharge after installing an update. Turn on **Automatic management** to start the on-demand controller and apply the saved thresholds. The photo-frame app can then run in the foreground. Turn the switch off or tap **Restore normal charging** to release iPadCharge’s assertion. The GUI distinguishes a pending start, an offline controller, disabled management and verified inhibition. Errors require attention. The service keeps the 120-second OS assertion timeout and rechecks battery data before renewing at 75 seconds.

Installation uses on-device `ldid -S` for both the native system app in /Applications and the controller in /usr/local/libexec. Neither uses an Apple developer provisioning profile or requires periodic Sideloadly re-signing. Trust and execution depend on the active Socket jailbreak. iPadCharge does not install, sign or change Socket itself.

Reboot ends the controller and its assertions. Apple manages charging until the jailbreak is reactivated and iPadCharge is enabled again. By default, open iPadCharge and turn management on. If **Resume on first open after reboot** was explicitly enabled and management was on before shutdown, the app requests restoration the first time it opens after reactivation. Thresholds and interval persist. The root-owned launchd definition registers a file-change trigger with RunAtLoad and KeepAlive false. Registration after jailbreak reactivation depends on Socket loading the installed LaunchDaemons. The GUI reports a startup failure if the service is unavailable.

For update or removal, disable management and unload /Library/LaunchDaemons/local.ipadcharge.controller.plist first. For removal, delete that plist, /Applications/iPadCharge.app, the installed ipadcharge CLI tools in /usr/local/bin and ipadcharged and controller.plist in /usr/local/libexec, then refresh uicache. Previous signed components are archived under /var/root/ipadcharge-standalone.BObKKS/previous-signed.tar.gz on the target. The original battery's physical suitability for unattended use remains unverified.

The controller distinguishes clearing inhibition from observing charge current. After releasing its assertion it independently checks its own ChargeInhibit inventory. Fresh positive current confirms charging. If current remains nonpositive after 45 seconds and at least two distinct fresh driver updates, the UI warns to check adapter power, device load and temperature. The warning also applies when management is disabled. Assertion creation, release results, owned counts and current observations are recorded in /var/run/ipadcharge/events.log with bounded rotation.

Temporary measurement anomalies preserve the previous valid charging policy and retry at the configured interval. The controller logs the rejection reason and recovers automatically. The grace period is ten minutes from the last trusted driver snapshot; reused timestamps do not extend it. Persistent monitoring loss releases inhibition while monitoring continues. The per-assertion OS expiry stays at 120 seconds. Assertion/configuration faults retain their separate failure handling.
