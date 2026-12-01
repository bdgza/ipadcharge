# iPad 4 investigation

## Target evidence supplied by the owner

The device is iPad3,5, board P102AP, with an A6X on platform S5L8950X. The supplied kernel report identifies Darwin 16.7.0, xnu-3789.70.16~21/RELEASE_ARM_S5L8950X. The OS is iOS 10.3.4 (14G61). Socket provides a semi-untethered jailbreak, Zebra manages packages and Dropbear accepts root SSH through the USB forward. The PMU is AppleD2018PMU. The owner reported 7.2 GB available on the data partition and 184 MB on the root filesystem. Device tools include /usr/bin/ldid (1:1.2.1), /usr/bin/dpkg and /usr/sbin/ioreg.

The owner's `ioreg -r -c IOPMPowerSource -w 0` located AppleARMPMUCharger. The Mac's `idevicediagnostics ioregentry AppleARMPMUCharger` returned battery data. The AppleSmartBattery lookup did not yield usable measurements.

| Owner's charger sample | Value |
| --- | --- |
| Temperature, Voltage, InstantAmperage | 3010, 3808, +795 |
| ExternalConnected, ExternalChargeCapable, IsCharging | Yes, Yes, Yes |
| DesignCapacity, MaxCapacity | 11560, 8200 |
| AppleRawCurrentCapacity, AppleRawMaxCapacity | 667, 8105 |
| CycleCount, AppleChargeRateLimitIndex, ChargerConfiguration | 467, 0, 3150 |
| BatteryData.StateOfCharge | 8 |
| BatteryData.MaxCapacity, FullAvailableCapacity, DesignCapacity, CycleCount | 8105, 8560, 11560, 467 |

Other observed keys include CurrentCapacity, AbsoluteCapacity, FullyCharged, AppleRawExternalConnected, BatteryInstalled, AdapterDetails and TimeRemaining. They can be absent in individual snapshots. The test fixture carries only values provided in the sample.

The reported maximum yields 70.9% of design capacity and the raw maximum yields 70.1%. The explicit SoC was 8%, while 667 / 8105 yields about 8.23%. The monitor labels its source and keeps these capacity families separate. Earlier diagnostics reported 28.3–30.1 °C. The manufacturer was Dynapack Electronics, battery manufacture date 11 February 2013 and device manufacture date 4 March 2013. The owner believes this is the original battery.

## powerd and assertion evidence

The owner copied /System/Library/CoreServices/powerd.bundle/powerd to ~/Desktop/ipad4-powerd. Their strings inspection found ChargeInhibit, DisableInflow, IOPMPowerSource, ExternalConnected, IsCharging and AppleRawExternalConnected. The supplied undefined-symbol inspection included IOConnectCallMethod, IOConnectCallScalarMethod, IORegistryEntrySetCFProperty and IOServiceMatching. The reported IOKit dependency version is 275.0.0. Neither assertion name appeared as a charger property during normal charging. These are observations of strings, dependencies and default registry contents. The code path taken by this iOS build remains unknown.

Apple's historical private header associates ChargeInhibit with battery charging and DisableInflow with AC input, and documents root privilege for initiating them. An inflow change could force operation from the battery and add cycles. The older Apple API header declares the following interfaces. [Private identifiers](https://github.com/opensource-apple/IOKitUser/blob/master/pwr_mgt.subproj/IOPMLibPrivate.h) · [Assertion interfaces](https://github.com/opensource-apple/IOKitUser/blob/master/pwr_mgt.subproj/IOPMLib.h)

```c
IOReturn IOPMCopyAssertionsStatus(CFDictionaryRef *status);
IOReturn IOPMAssertionCreateWithName(CFStringRef type, IOPMAssertionLevel level,
                                    CFStringRef name, IOPMAssertionID *identifier);
IOReturn IOPMAssertionRelease(IOPMAssertionID identifier);
```

The copy operation returns aggregate assertion levels by type. The caller owns the returned dictionary on success. Apple's pmset source uses this query to inspect assertion states. An identifier returned as a key is evidence of recognition by the query. An absent key leaves recognition unresolved. [Apple pmset source](https://github.com/apple-oss-distributions/PowerManagement/blob/main/pmset/pmset.m)

Local inspection found all three names in the iOS 10.3 IOKit stub. The target probe results below establish runtime symbol availability, permission to query and identifier recognition. The utility looks up all three symbols and calls only the copy operation. ChargeLimiter provides project background and reports separate support checks for each mechanism. [ChargeLimiter](https://github.com/lich4/ChargeLimiter)

## Local build and test record

The Apple Silicon host has Apple clang 21.0.0 in Xcode 27.1. The 10.3 SDK contains public CoreFoundation headers, ARMv7 framework stubs and device_types.h. IOKitLib.h is absent. The five registry calls in src/registry.c use signatures checked against Xcode's macOS IOKitLib.h and IOTypes.h. The device SDK supplies the Mach types and io_name_t. [Apple IOKit declarations](https://github.com/apple-oss-distributions/IOKitUser/blob/main/IOKitLib.h) · [Legacy SDK repository](https://github.com/theos/sdks)

The owner previously ran an ARM-mode exit-42 program on the target. A Thumb build with an even entry address had crashed on startup with SIGBUS. For this CLI, Xcode's linker classified the original mixed device/simulator framework stubs as simulator libraries. Extracting the ARMv7 exports with `xcrun tapi archive --extract armv7` resolved this issue. Local thin copies include CoreFoundation, IOKit and the libSystem umbrella. The supplied stubs also omit public strcmp and memset exports. The CLI compares ASCII command words directly and initializes the registry output fields it uses.

| Command on 26 November 2026 | Observation |
| --- | --- |
| `make` | Created build/ipadcharge with the prescribed -marm, ARMv7, iOS 10.0 target and 0x4000 segment alignment |
| `make inspect` | file identifies Mach-O executable arm_v7. __TEXT vmaddr 0x4000, fileoff 0. LC_MAIN entryoff 16384 resolves to _main at 0x8000. Its first 32-bit ARM instruction is e92d40b0 (push). Minimum iPhoneOS is 10.0. |
| `xcrun otool -L build/ipadcharge` | CoreFoundation 1349.7.0, IOKit 275.0.0, libSystem.B 1238.60.2 |
| `make test` | Seven macOS fixture tests passed, including nullable JSON, fallback ratios, signed current, privacy, CLI errors and interruption during a long watch interval |

## Physical validation on 26 November 2026

The owner approved deployment. The existing USB iproxy forward reached Dropbear at 127.0.0.1:2222. Verified iPad3,5 and Darwin 16.7.0, transferred with legacy SCP to a temporary directory under /var/root, signed with /usr/bin/ldid -S, and ran the staged executable before moving it to /var/root/ipadcharge. The final installed build includes the read-only Phase 2 commands.

| On-device command | Observed result |
| --- | --- |
| `/var/root/ipadcharge --version` and `--help` | 0.1.0 and expected CLI usage |
| `/var/root/ipadcharge status --json` immediately followed by `/usr/sbin/ioreg -r -c IOPMPowerSource -w 0` | Same UpdateTime 1795693197. The CLI's 31.1 °C, 3842 mV and +788 mA corresponded to registry integers 3110, 3842 and 788. Both reported explicit SoC 8, charging, external power present and charge-capable, fully charged false. This ioreg accepted the text command. Its archive invocation with -a failed. |
| `/var/root/ipadcharge status` and `info` | Read AppleARMPMUCharger, com.apple.driver.AppleARMPlatform, 467 cycles, rate index 0, charger configuration 3150 and adapter rating 7 W. Adapter voltage/current ratings were unavailable. |
| `/var/root/ipadcharge watch --interval 5` | Read times advanced at five-second intervals. UpdateTime stayed 1795693176 across four reads and advanced to 1795693197 at the next comparison. Ctrl+C returned 0. Default watch also displayed a sample and exited 0 on Ctrl+C. |
| `/var/root/ipadcharge probe` | Both service classes matched. All three IOPM symbols resolved. The status dictionary contained ChargeInhibit and DisableInflow. Exit 0. |
| `/var/root/ipadcharge assertions` | Query returned 20 aggregate types. ChargeInhibit and DisableInflow each had level 0. EnableIdleSleep and PreventUserIdleSystemSleep had level 1. Exit 0. |

Mac USB diagnostics (`idevicediagnostics ioregentry AppleARMPMUCharger`) independently retrieved the registry, including 3110 temperature, 3841 mV, +797 mA and the same capacity ratings. It reads the same driver. The repeated driver timestamp tracks Unix read time closely here and can lag it across several samples.

The coconutBattery iPad view showed 1232 mAh of 8105 mAh (15.2%), design 11560 mAh, health 70.1%, 467 cycles, 31.2 °C and charging with 3.0 W. A nearby CLI sample showed 1236 raw mAh of 8105, the same design capacity and cycle count, 31.2 °C, 3843 mV and +800 mA (about 3.07 W). The reported maximum of 8200 mAh yields the CLI's 70.9% health. These readings support the assumed units during USB charging. Discharging-current polarity has only fixture coverage.

BatteryData.StateOfCharge remained at 8 throughout these observations while raw capacity increased. Its update cadence is unresolved. For future threshold work, keep this field diagnostic and compare the two capacity families using fresh snapshots. The observations establish agreement between software readouts. Electrical charge inhibition remains untested.

## Percentage study during ordinary USB charging

On 26 November 2026, the Mac collected 41 pairs of read-only USB queries from 12:48:17 to 12:55:09 CET, a span of 412 seconds. Each iteration read the charger registry, timestamped its retrieval on the Mac, queried the paired iOS battery domain, then waited ten seconds. The iPad stayed connected and charging in every sample, with +741 to +801 mA battery current. The CSV retains the inputs to both ratios. [Timestamped charging measurements](measurements/2026-11-26-usb-charging.csv)

| Measurement | First | Last | Updates observed after the first sample |
| --- | ---: | ---: | ---: |
| BatteryData.StateOfCharge | 8% | 8% | 0 |
| AppleRawCurrentCapacity / AppleRawMaxCapacity | 1312 / 8105 = 16.1875% | 1400 / 8105 = 17.2733% | 20 |
| CurrentCapacity / MaxCapacity | 1394 / 8200 = 17% | 1476 / 8200 = 18% | 1 |
| AbsoluteCapacity, original units | 1971 | 2058 | 20 |
| UpdateTime, Unix seconds observed | 1795693685 | 1795694092 | 20 |
| iOS battery-domain BatteryCurrentCapacity | 17% | 18% | 1 |

The 21 distinct driver timestamps advanced at intervals of 20–21 seconds. AbsoluteCapacity and raw capacity advanced on each of those updates. The host retrieval time was 2–17 seconds later than UpdateTime, including any clock difference between devices. The nested dictionary had no update timestamp of its own. At the first 18% iOS reading, raw capacity was 1378 / 8105 (17.002%), and the nested field still read 8%.

The owner read **17%** directly from the status bar at the beginning of the study. The first iOS battery-domain query returned 17. The reported registry ratio agreed with the battery domain in 41 of 41 rows, including the transition to 18%. A separate MobileGestalt query later returned 18. The status bar had one direct visual observation. coconutBattery displayed **16.2%** at 1312 / 8105 mAh and later **17.1%** at 1383 / 8105 mAh. Both pairs appear in the capture and agree to the precision of its display.

A whole-percent rounding rule applied to the contemporaneous raw ratios cannot explain the 8% reading. The nested field behaved like an older snapshot through both this window and the earlier read-only validation. Its refresh trigger, cache owner and eventual update interval remain unknown. It is unsuitable as a sole threshold input on this hardware. The raw ratio gave the most frequent charge-trend updates. The reported ratio tracked the user-visible system estimate in this range. AbsoluteCapacity changed with the raw trend, but its units and denominator remain unresolved. The study covers active USB charging at low SoC and does not establish behavior around future thresholds, after reboot, during discharge or near full charge.

### Collection and IOKit evidence

The USB collector extracted the IORegistry dictionary from the first command and the numeric answer from the second. The third command provided a separate spot check. The saved evidence CSV contains these external observations. The application's CSV has separate columns for its native IOPS queries.

```sh
idevicediagnostics ioregentry AppleARMPMUCharger
ideviceinfo -q com.apple.mobile.battery -k BatteryCurrentCapacity
idevicediagnostics mobilegestalt BatteryCurrentCapacity
```

The actual iOS 10.3.4 armv7s dyld cache on this iPad exports IOPSGetPercentRemaining, IOPSCopyPowerSourcesInfo, IOPSCopyPowerSourcesList and IOPSGetPowerSourceDescription from IOKit. This was verified by reading the framework's Mach-O export trie through the existing USB SSH connection. The legacy SDK stub also lists all four. Version 0.2.0 resolves them at runtime. The direct API returns an integer percentage plus a success/error code. Apple documents 100 as a possible output on failure, so the monitor discards the value on any error. The separate snapshot path checks the internal battery identity, presence when supplied, and both capacity fields. It releases the owned snapshot and source list. [Apple percentage API](https://github.com/apple-oss-distributions/IOKitUser/blob/main/ps.subproj/IOPowerSourcesPrivate.h) · [Apple snapshot API](https://github.com/apple-oss-distributions/IOKitUser/blob/main/ps.subproj/IOPowerSources.h) · [Power-source keys](https://github.com/apple-oss-distributions/IOKitUser/blob/main/ps.subproj/IOPSKeys.h)

The physical battery-domain result and actual library exports are confirmed separately. The installed 0.1.0 tool predates the IOPS queries. Existing query tools checked on the iPad did not provide a way to run the new calls directly. The read-only device constraint kept the new binary on the Mac. Exact values, source descriptions and permission behavior returned by these two native paths remain pending a future authorized deployment.

### Build and verification

A clean `make`, `make test` and `make inspect` succeeded for version 0.2.0. The binary is ARMv7, minimum iOS 10.0, with 0x4000 segment alignment and LC_MAIN offset 16384 mapping to ARM code at _main (0x8000). All 11 macOS tests passed, including constancy of the nested field across advancing samples, old and future timestamps, partial ratios, IOPS error/identity handling and repeated CSV records interrupted with Ctrl+C. Replaying all 41 captured registry rows through the compiled host decoder reproduced both capacity ratios to within 0.000001 percentage point.

## Review of the proposed supervised experiment

Hardware inhibition is unverified. Baseline logging and a visible percentage change alone cannot establish either electrical inhibition or recovery. The following plan requires separate approval.

1. At moderate charge with a steady load, log a five-minute charging baseline, an inline meter's total USB input, raw and reported capacity, battery current, temperature, voltage and power flags. Resolve any disagreement large enough to change the test decision. Require advancing driver timestamps. Allow at least one new driver update before interpreting a current change.
2. Bound a future ChargeInhibit trial to **120 seconds maximum**. The target library exports IOPMAssertionCreateWithDescription. Apple's interface accepts a timeout and a release action at creation. Set both together so a crash between creation and timeout setup cannot leave an unbounded request. Verify on this OS that powerd enforces expiry and release on client death before approving the charge-changing trial. A future separately authorized benign test could check generic cleanup, while ChargeInhibit-specific behavior would still need verification. [Apple assertion timeout and release semantics](https://github.com/apple-oss-distributions/IOKitUser/blob/main/pwr_mgt.subproj/IOPMLib.h)
3. The client must release its own ID on normal exit, interruption or read failure. A second observer should check return toward baseline after timeout, process death or SSH loss. A local timer and a signal handler cannot guarantee cleanup after SIGKILL. The OS-enforced timeout and target-specific cleanup guarantees have not been demonstrated. Stop if those prerequisites remain unresolved, monitoring fails, temperature rises unexpectedly or the battery begins materially discharging.
4. After explicit release or expiry, verify the assertion level returns to baseline and ordinary charging resumes over five minutes. Evaluate battery current and external input together across baseline, trial and recovery. A status flag, successful API call or USB input reading alone is insufficient. If recovery is unclear, end the trial, remove external power and record the outcome as inconclusive. The original battery and the small number of fresh samples in 120 seconds limit any inference about long-term or unattended use.

## Version 0.2.0 deployment and live IOPS validation

On 26 November 2026 the owner approved deployment and a bounded device CSV. Preserved the exact 69,324-byte ARMv7 binary before editing the source. Its pre-signing SHA-256 is `8ec7a7ca30d0553281c073155bda3a96547b53c44a647e04b5fb5024e316ffa3`. Transferred by legacy SCP over USB, signed with `ldid -S` in a staging directory, checked version and JSON, then installed at /var/root/ipadcharge.

`--version`, `--help`, `status`, `status --json`, `info`, `probe` and `assertions` succeeded. Watches with the default interval and a one-second interval exited 0 on SIGTERM. The five-second CSV watch flushed its first record before unplugging. The probe found all four IOPS symbols. The aggregate assertion query returned 20 types and showed PreventUserIdleSystemSleep already active at level 1. The only assertion API called by the monitor was the copy-status query.

At device read time 1795694666 (UpdateTime 1795694662), IOPSGetPercentRemaining returned 19%. The 0.2.0 code publishes that value only on IOReturn 0 and a result in 0–100. The independent internal-source ratio was also 19%, establishing that IOPSCopyPowerSourcesInfo returned a snapshot, IOPSCopyPowerSourcesList returned a usable list and IOPSGetPowerSourceDescription returned an identifiable internal battery with valid capacities. Those three functions return references and provide no numeric error code. Version 0.2.0 does not log individual source-list counts or the underlying dictionary. The display ratio was 1558 / 8200 = 19%. Raw charge was 1525 / 8105 = 18.816%. A nearby coconutBattery reading was 1529 / 8105 = 18.9%. The nested field had moved from the previous study's 8% to 18%, showing that it can refresh over a longer interval. Its update trigger remains unknown. Adapter voltage and current ratings were unavailable. Adapter power was 7 W. The iOS battery domain read 19% during validation and again after reconnect. The owner observed 20% before unplugging and 19% after reconnect. These visual readings were asynchronous.

## Benign assertion lifecycle protocol

The owner approved one four-case study on 26 November 2026. All four cases were executed. [Observed lifecycle results](#observed-lifecycle-of-the-idle-sleep-assertion) The bench is a separate build target, `make build/lifecycle`. It fixes the type to PreventUserIdleSystemSleep and supplies a 30-second TimeoutActionRelease in the create call. There is no arbitrary assertion type or unbounded creation mode. The underlying iOS 10-compatible signatures and numeric PID-keyed enumeration are documented by Apple. [Assertion interfaces and per-process query](https://github.com/apple-oss-distributions/IOKitUser/blob/main/pwr_mgt.subproj/IOPMLib.h) · [Historical timeout actions](https://github.com/opensource-apple/IOKitUser/blob/master/pwr_mgt.subproj/IOPMLib.h)

After approval only, sign a bench copy under /var/root. Use two independent USB SSH connections with separate transports. The observer must survive closure of the owner's transport. Capture device timestamps and exit codes on the Mac. Each owner prints its PID and start token, then waits five seconds before creating one uniquely named assertion. Poll `lifecycle -o PID START` from a separate process at one-second intervals. Confirm the same PID, exact trial name, type and positive level while active. Record creation ID and return codes. A query error, unreadable entry, missing positive observation or lost observer makes a trial inconclusive. An inactive row shows deactivation. Record disappearance separately. Other processes holding the same type may keep the aggregate level nonzero.

| Case after approval | Owner and independent checks |
| --- | --- |
| Explicit release | Run `lifecycle -r`. At 12 seconds the owner releases its ID and remains alive eight more seconds. Verify release returns zero and the observer sees the specific row disappear while the PID lives. |
| Server timeout | Run `lifecycle -t`. Observe the named row disappear near 30 seconds while the owner is alive and has issued no release. Allow two one-second observer polls for timing jitter and record actual latency. The owner attempts fallback release at 45 seconds and reports the result. Absence first seen after fallback cannot prove expiry. |
| Client death | Start a fresh `-t` trial. After a positive observation and well before expiry, verify the PID still belongs to that trial, then terminate only that disposable owner with SIGKILL. Check for disappearance before the timeout. TERM or HUP invokes client release and tests a different path. |
| SSH loss | Start another `-t` in a dedicated foreground SSH PTY. After observing it active, close only that client transport. Record whether the owner survives, receives HUP and releases, exits, or persists until timeout. Keep the observer running through the deadline and check PID liveness. A disappearing session alone says nothing about assertion cleanup. |

Run one trial at a time. Establish observer visibility and explicit release first. Stop on a missing symbol, denied query, create/release failure requiring investigation, unexpected sleep behavior, or a row surviving its deadline. Verify cleanup before the next trial. Independent records from repeated successful cases would support the tested generic lifecycle on this OS. ChargeInhibit handling and electrical recovery remain separate unknowns.

## Conditions for a later ChargeInhibit trial

The five-minute baseline and recovery periods and the 120-second maximum in the earlier plan remain proposals. Obtain explicit approval for the exact charge-changing trial after reviewing generic lifecycle evidence. Verify a stable supply, an inline USB meter that preserves the adapter's behavior, steady device load, a moderate battery level, positive charge current and at least two distinct driver updates before starting. Use separate owner and observer clients. Track owner-specific assertion state, driver update times, external-power and charging flags, signed battery current, raw capacity trend, temperature, voltage and metered input. USB input includes system load. Predeclare what meter resolution and baseline variation can distinguish in two minutes.

Expect battery current to fall toward zero while external input continues, followed by return toward the ordinary charging baseline after release. Require multiple fresh readings and corroborating meter behavior. Abort and explicitly release on monitoring loss, a disconnect, a heating or voltage anomaly, sustained unexpected battery discharge, or expiry without observed cleanup. On loss of the client rely only on previously demonstrated safeguards and verify from the independent observer. If normal behavior cannot be verified, stop and disconnect external power under supervision. This plan provides no evidence for safe unattended or persistent operation.

## Version 0.3.0 selection and verification

The new display uses the validated direct IOPS reading, falling back to the reported registry capacity ratio. The raw ratio and legacy nested integer remain independently visible. A failed direct query produces its unsigned IOReturn in machine output and cannot substitute the nominal error-output value of 100. If the direct value and reported ratio are both unavailable, the display percentage and its provenance are unavailable.

The JSON and CSV schema advances to 2 because charge_percent and charge_source now refer to the selected display percentage. Watch compares consecutive driver timestamps and emits first, repeated, advanced, regressed, future or unknown. The snapshot age and the signed percentage-point differences expose clock and source behavior separately. A single sample carries no cross-sample progression claim. A repeated integer at a fresh driver update can be consistent with a changing fractional charge.

A clean build with the existing flags produced a 69,324-byte ARMv7 executable. Inspection found an iOS 10.0 minimum, 16 KiB segment alignment and LC_MAIN file offset 16384 resolving to ARM instructions at _main 0x8000. All 12 host tests passed, including selection precedence, query failure, missing CSV cells, false external power, signed discharge current and consecutive equal, advancing and regressing timestamps. At the end of this build phase the iPad still ran 0.2.0. The optional benign bench cross-compiled separately.

Five post-reconnect USB comparisons matched the iOS domain at 19% (1539 / 8100). The raw denominator was now 8014 mAh, versus 8105 at deployment; reported maximum was 8100 mAh, versus 8200. The source of the revision is unknown. Recompute both ratios from operands within each snapshot. A change in the denominator can move a percentage independently of current flow. [Post-reconnect USB comparisons](measurements/2026-11-26-reconnected-usb.csv)

### Unplug log retrieval status

The approved device command was a five-minute `timeout 300 /var/root/ipadcharge watch --csv --interval 5` with stdout redirected to /var/root/ipadcharge-study.E4WHC8/ordinary.csv before unplugging. Its first row was verified on the device. USB removal ended SSH, and the first attempt to reuse the connection after reconnect returned SSH exit 255 (permission denied). A subsequent authenticated connection retrieved the original file. The operator’s status-bar observations and the post-reconnect USB comparisons supplement the timestamped rows. [Recovered discharge data](#original-unplug-capture) The host fixture confirms how missing, repeated and disconnected samples are encoded.

The attached iPad was around 19–20% during this session. The moderate range proposed for a future intervention remains outside the physical validation data.

## Version 0.3.0 physical validation, 26 November 2026

### Original unplug capture

The original device CSV contains 60 data rows spanning exactly 300 seconds (read times 1795694705–1795695005). The Mac and device copies have the same POSIX cksum, 2133354309 over 9617 bytes. The device's watch error file was empty. The logger recorded the unplug and reconnection even though USB SSH disconnected. A replacement unplug capture was unnecessary. [Original schema 1 CSV](measurements/2026-11-26-v030/ordinary.csv)

| Power state | Rows / distinct driver updates | Observations |
| --- | --- | --- |
| USB before unplug | 11 / 3 | External, capable and charging flags true. Current +777 to +796 mA. Raw remaining rose from 1533 to 1542 mAh. |
| Battery alone | 19 / 5 | All three flags false. The first disconnected update still showed +626 mA. The following four updates read −757, −820, −769 and −765 mA. |
| USB after reconnect | 30 / 8 | All three flags true. The first update still showed −759 mA. Subsequent readings were +720 to +801 mA. |

During disconnection the driver timestamp advanced from 1795694760 to 1795694841 in four 20–21 second intervals. Raw remaining fell from 1546 to 1512 mAh. Across the four negative-current updates with the same raw maximum (8117 mAh), it fell from 1526 to 1512 mAh over 61 seconds. The direction agrees with ordinary battery discharge. The first transition sample in each direction demonstrates why a single reading immediately after a cable change can be misleading.

The direct IOPS percentage, internal IOPS description ratio and reported registry ratio matched in all 60 rows, including the observed 20% to 19% transition on battery. The nested field stayed at 18%. These samples establish the sign convention on this device over this interval. They leave per-sensor acquisition timing and behavior elsewhere in the charge range unresolved.

### Capacity estimates across reconnect

At driver time 1795694854 just after reconnect and at 1795694874 twenty seconds later:

| Registry family | First remaining / maximum | Next remaining / maximum | Maximum minus remaining |
| --- | ---: | ---: | ---: |
| Raw | 1510 / 8117 mAh (18.603%) | 1407 / 8014 mAh (17.557%) | 6607 mAh in both snapshots |
| Reported | 1558 / 8200 mAh (19%) | 1458 / 8100 mAh (18%) | 6642 mAh in both snapshots |

Both numerator and denominator moved by the same absolute amount within each family, 103 mAh raw and 100 mAh reported. Holding the original raw denominator fixed, the numerator change contributes −1.269 percentage points. Applying the new denominator adds 0.223 points, leaving a net −1.046 points. The simultaneous shifts are consistent with a revision to the gauge estimates. They do not establish a sudden physical loss of 103 mAh or identify the algorithm or trigger. At the next six updates the raw maximum held at 8014 mAh, the battery current was positive and raw remaining rose to 1434 mAh. Changes in estimated capacity, measured current and change in actual stored charge are distinct quantities.

### Deployment, command results and schema 2

Installed the existing 0.3.0 ARMv7 executable after signing and a successful staged version/JSON check. The previous signed binary was copied and executed as 0.2.0 before replacement. Recovery copies are at /var/root/ipadcharge-validation.9bw4Qq/ipadcharge-0.2.0.signed on the iPad and build/releases/ipadcharge-0.2.0.signed on the Mac (matching cksum 3592408256, 69808 bytes). The Mac also retains the unsigned 0.2.0 artifact. The staged signed lifecycle bench is in the same device study directory.

Help, version, status, JSON, info, probe, aggregate assertions and all three watch formats ran. Default and custom human watch returned 0 on SIGTERM. An invalid interval returned 2. Schema 2 JSON at read time 1795696065 returned 21% from IOPSGetPercentRemaining, return code 0. Both reported and internal IOPS ratios were 21%, raw was 20.66383828%, and nested SoC was 18%. The display-minus-raw difference was +0.336161717 percentage points. Timestamp progression was single, with an 11-second snapshot age. Adapter voltage and current ratings remained unavailable. The reported-ratio fallback has host fixture coverage; direct IOPS succeeded during the physical run. [Command transcript](measurements/2026-11-26-v030/device-commands.txt) · [Human watch and exit codes](measurements/2026-11-26-v030/device-watch.txt)

The 14 two-second CSV samples had one first, twelve repeated and one advanced timestamp classification. Recalculation of snapshot age, source differences, display selection and progression matched every row, and the columns matched the JSON keys. Future and regressing timestamps, failed queries and missing inputs remain fixture cases. The host suite passed 12/12. Mach-O inspection confirmed ARMv7, a 10.0 minimum and ARM code at _main. [Physical schema 2 CSV](measurements/2026-11-26-v030/schema2-watch.csv) · [Host test results](measurements/2026-11-26-v030/host-tests.txt) · [Mach-O inspection](measurements/2026-11-26-v030/macho.txt)

### Ordinary charging through 22%

Twelve paired USB registry and iOS battery-domain reads spanned 333 seconds. The device stayed connected and charging. The iOS battery domain and reported ratio agreed at 21% for six reads and 22% for six. Raw remaining rose from 1644 to 1718 mAh at a constant raw maximum of 8014 mAh. Current ranged from +574 to +801 mA. Reported maximum held at 8100 mAh, while nested BatteryData.MaxCapacity held at 8105 mAh and nested SoC at 18%. The operator chose to finish at the current level. Measurements at moderate charge remain outstanding. [Ordinary charging measurements](measurements/2026-11-26-v030/ordinary-usb.csv)

### Observed lifecycle of the idle-sleep assertion

One trial per case ran on iPad3,5 with iOS 10.3.4. Each create returned zero. Every observer query returned zero during the four trials. Before each intervention the independent observer identified the positive level (255) under the expected PID, exact trial name and type. Each row disappeared before the next trial began. Times below are device Unix seconds. First absence is the time of an observer poll.

| Trial | Owner PID / assertion ID | Create | Intervention or API result | First observed absent |
| --- | --- | ---: | --- | --- |
| [Explicit release](measurements/2026-11-26-v030/lifecycle-release.txt) | 1665 / 36948 | 1795696247 | Release returned 0 at 1795696260 | 1795696260, owner alive |
| [OS timeout](measurements/2026-11-26-v030/lifecycle-expiry.txt) | 1754 / 36949 | 1795696285 | No client release before expiry. Later fallback release returned `0xe00002c2` at 1795696333 | 1795696316, 31 s after create, owner alive |
| [Process termination](measurements/2026-11-26-v030/lifecycle-death.txt) | 1948 / 36950 | 1795696360 | Verified the active owner and its executable, then sent SIGKILL at 1795696363. No release call recorded | 1795696364, owner gone |
| [SSH disconnection](measurements/2026-11-26-v030/lifecycle-disconnect.txt) | 1986 / 36954 | 1795696417 | Closed the owner's SSH transport at 1795696420. Its foreground PTY client logged SIGHUP and release result 0 that second | 1795696421, owner gone. Observer continued through 1795696449 |

An initial host launch without a usable PTY failed before a PID or token was published. The run stopped. A subsequent device check found no owner process or owner log. The transport was checked with a harmless command before the four recorded trials. [Prelaunch diagnostic](measurements/2026-11-26-v030/lifecycle-prelaunch.txt)

The system-wide PreventUserIdleSystemSleep level was 1 before and after the study. The per-owner observations establish cleanup even with that background level. Device-side owner logs are preserved alongside the observer transcripts. [Final aggregate](measurements/2026-11-26-v030/final-assertions.txt)

This run verified explicit release, OS expiry while the client lived, and early cleanup after forced death for the fixed idle-sleep assertion. Disconnect exercised the foreground client's SIGHUP release handler. A surviving detached client or a silent network partition could behave differently. One observation per case does not establish a failure rate. ChargeInhibit acceptance, expiry, effect on current, and electrical recovery are still unverified. The proposed supervised charging trial still requires a moderate baseline, an independent meter and separate explicit approval. [Proposed trial conditions](#conditions-for-a-later-chargeinhibit-trial)

A second build from a clean source copy compiled both ARMv7 executables with the existing Makefile and passed all 12 host tests. It preserved the installed artifacts and rollback files. [Clean build](measurements/2026-11-26-v030/clean-build.txt) · [Test results](measurements/2026-11-26-v030/clean-build-tests.txt) · [Mach-O inspection](measurements/2026-11-26-v030/clean-build-inspection.txt)

## Moderate-charge feasibility preflight

The operator saw 61%. Over USB, the iOS battery domain and reported registry ratio (5002 / 8200 mAh) both read 61%. Raw remaining was 4939 / 8122 mAh (60.81%). The snapshot was 16 seconds old, with external power and charging true, +769 mA, 4.016 V and 28.50 °C. This is one ordinary charging snapshot. [USB record](measurements/2026-11-26-feasibility/moderate.json)

The opt-in ARMv7 target `build/feasibility` reuses the owner and observer from the lifecycle bench. It fixes the type to ChargeInhibit, requests explicit release after 90 seconds and specifies a 120-second server release timeout. SIGINT, SIGTERM and SIGHUP request early release. Only the observer and explicit-release modes are available. The timeout and release behavior for this type await physical verification. The original unsigned 0.3.0 monitor is preserved in `releases/0.3.0/ipadcharge` with SHA-256 `b810ffbeab72cb1f08702eca0cd03e0c58f156a1d9033ebfda513628a78f11cf`.

Host tests passed 12/12. Five invalid bench invocations returned usage status 2, and binary inspection verified the fixed type in each bench. The operator confirmed that a suitable inline USB meter was unavailable. The bench stayed on the Mac. Physical feasibility remains inconclusive. A future supervised trial requires the meter, a five-minute baseline, independent observer, CSV monitoring and five-minute recovery. [Targeted checks](measurements/2026-11-26-feasibility/targeted-tests.txt) · [Host suite](measurements/2026-11-26-feasibility/tests.txt)

## Supervised ChargeInhibit result

Preliminary functional support on this iPad at 63%. Under the operator’s revised protocol, the five-minute baseline showed +750 to +770 mA. Create returned zero for assertion 37659 at device time 1795702900. The independent assertion observer saw level 255. The first inhibited update retained +768 mA, then five fresh updates measured −12, −11, −19, −12 and −12 mA. Raw remaining held at 5046 mAh across those five updates. External power stayed connected, charging was false and the iPad continued answering queries. The operator saw the charging icon throughout and coconutBattery change from 3.1 W charging to 75 mW discharging.

At 96 seconds the assertion was still active. The observer stopped the owner transport, the SIGHUP handler released successfully and the observer verified absence. The intended 90-second client release timing needs correction before automation. The 120-second OS deadline was never reached. Charging resumed at +777 mA on the next driver update after the release transition. The operator observed coconutBattery return to 3.1 W charging and requested an early end to recovery logging. Aggregate ChargeInhibit returned to zero. There was no independent electrical meter. All 15 host tests passed, including three simulated threshold-controller tests. [Battery CSV](measurements/2026-11-26-feasibility/supervised.csv) · [Observer](measurements/2026-11-26-feasibility/lifecycle-release.txt) · [Cleanup](measurements/2026-11-26-feasibility/cleanup.txt) · [Tests](measurements/2026-11-26-feasibility/final-tests.txt)

## Native application validation

On iPad3,5 the home-screen app opened and the operator confirmed both orientations. With the GUI switch enabled at 66%, the controller reported an owned active assertion, the charging flag cleared and current fell to −14 mA. The home-screen indicator continued to show charging. From the Home screen, setting the upper threshold to 75% retained inhibition. Setting the lower to 67% released it. External power stayed connected and current recovered to +773 mA. Restored disabled 40/65/30 preferences. The standalone bounded helper started and stopped the service. Final status was offline with aggregate ChargeInhibit zero. The original read-only monitor is still available under /var/root.

The original bench counted one nominal second for each sleep, accumulating scheduling delays. The correction compares elapsed Mach time to the deadline after each wake. A device timing-only test of that same wait returned after 90.091 seconds. This addresses cumulative drift. Attribution of every second of the original overrun, scheduling under suspension, ChargeInhibit-specific server expiry and independent electrical behavior remain unverified. The standalone controller uses 120-second OS leases, with client renewal targeted at 75 seconds, owned assertion checks, and early release on failure. The 75-second renewal path awaits extended device validation. A stale/missing heartbeat displays offline.

All 17 automated tests passed. Mach-O inspection covered the diagnostic CLI, management CLI, native controller, UIKit executable and corrected bench. Service validation used detached device-side timeout. A manual launchd load returned invalid path, and bootstrap/kickstart could not start the job. Automatic startup remains disabled. [Validation records](measurements/native-app/)

## Standalone installation

The previous GUI required a live heartbeat before enabling its switch. After the external three-minute launcher stopped, it had no route to start the controller. The updated GUI wakes the installed launchd job through its WatchPaths trigger. The owner consumes a one-use request checked against the boot timestamp and the saved configuration. The installed binaries matched their on-device ldid-signed staging copies. On this iPad, launchctl listed the newly registered job as waiting with zero runs. A disabled wake check started the controller within one second. Final readings were management disabled, held assertion zero, aggregate ChargeInhibit zero and configuration 40/65/30. No charging experiment or reboot was performed. The 17 existing host tests and two new request/renewal tests passed.

## Lower-threshold status correction, 27 November 2026

Captured the fault before modifying or stopping PID 2661. It reported Apple-managed charging and no held assertion at 35%. Aggregate ChargeInhibit and DisableInflow were zero. IOPMCopyAssertionsByProcess succeeded and listed only assertiond's idle-sleep assertion, with no iPadCharge owner or charging assertion. Fresh snapshots showed −428, −372 and −374 mA, external power connected/capable and charging true, a 7 W adapter rating and 39.8 °C. Adapter voltage/current ratings were missing. This capture rules out an outstanding charging assertion at that time. The old build had no creation/release event log, so historical return codes around the threshold crossing are unavailable. Insufficient available input power, load and temperature remain possible explanations for continued discharge. The precise physical cause was not established.

Corrected the misleading controller message. Normal charge requires an observed positive signed current. Release is followed by an independent per-owner assertion inventory check, and renewal refuses to create another assertion if that inventory is nonempty or unavailable. Added bounded event logging and a warning after 45 seconds with two fresh updates without positive current. Host regression covers renewal followed by lower-threshold release, negative current warning and later positive confirmation. All 19 tests passed. Updated binaries were signed with ldid and installed with management disabled. The prior signed app and controller are archived at /var/root/ipadcharge-release-fix.BSdDim/rollback.tar.gz. [Fault capture](measurements/release-bug/)

On-device confirmation after installation showed “Management disabled; Warning: no charge; check adapter/load/temperature”, zero owned assertions and −400 mA at 39.9 °C on a five-second-old snapshot. Ordinary positive charging had not resumed. The remaining power/thermal issue requires a physical supply/load check.

## Recoverable ownership guard, 27 November 2026

Before modifying the owner, captured successful releases and recreations every 75–76 seconds. Release of ID 33079 returned zero, immediately followed by the ownership guard. At capture time aggregate ChargeInhibit was zero and the PID-keyed inventory contained no iPadCharge assertions. The failure was latched because enable rewrote the same token. A transient inventory entry following release is consistent with the capture; the exact rejected entry was not logged.

The guard now validates AssertLevel, ignores inactive entries and allows three seconds for a successfully released entry to disappear before renewal. It retains the requested hysteresis state while waiting. Cleanup releases only matching ChargeInhibit assertions named iPadCharge controller under the current PID, using their validated IDs, and requires a subsequent empty inventory. Each GUI/CLI enable supplies a fresh request so confirmed cleanup can clear the failure. Query failures and mismatched active entries continue to block control.

Three ownership/recovery tests and two demand/renewal tests passed, including a delayed post-release inventory row and failed-owner retry. Installed with ldid. A brief enable showed enabled=1, held=1 and aggregate ChargeInhibit 1; disable showed enabled=0, held=0, aggregate zero and no owner assertions. Defaults remained 40/65/30. Signed executables are replaced atomically because iOS rejected an in-place overwritten control CLI until its inode was replaced. Rollback is at /var/root/ipadcharge-ownership-fix.4t38vU/rollback.tar.gz. [Capture and verification](measurements/ownership-fix/)

## Empty assertion inventory root cause, 29 November 2026

Captured the recurring fault before reset. ID 36879 was released successfully at 1795899627. The immediately following precreate-owned result was 0xffffffff (the local -1 error sentinel), not a positive assertion count. The current per-process dictionary contained no iPadCharge assertions. With the screen locked, a read-only probe reproduced IOPMCopyAssertionsByProcess returning 0 with a NULL output dictionary. The controller had incorrectly classified this successful empty result as query failure, then labeled it unexpected ownership.

The correction treats success plus NULL as an empty inventory. Nonzero API results and malformed dictionaries still fail validation. Genuine query errors now log their API result and display inventory unavailable. Active owned entries log their identifiers and levels. Assertion operations remain serialized in the one owner loop under the exclusive process lock, with release before create and the existing bounded OS expiry. No increase in transition tolerance was made. No assertion triggered this particular safeguard; it was the empty inventory after release.

The targeted regression reproduces successful release, NULL empty inventory, renewed creation, lower-threshold release and cleanup. The ownership scope regression verifies cleanup affects only matching assertions under the current PID while unrelated owners and names are preserved. Both tests passed. [Captured result and verification](measurements/lifecycle-fix/)

Installed via ldid with signed rollback at /var/root/ipadcharge-empty-fix.Y9rN2S/rollback.tar.gz. The corrected disabled owner was verified while the screen remained locked: inventory-empty result zero, remaining-owned zero, aggregate ChargeInhibit zero. Current was −6 mA, so the display correctly reported awaiting charge. GUI and 40/65/30 preferences were preserved; management was left disabled.

## Transient measurement recovery, 1 December 2026

Replaced immediate latching on an isolated measurement rejection with a recoverable ten-minute grace period, as requested. Rejected samples do not update the accepted driver timestamp or make threshold decisions. Read failures, unknown external state, absent display charge, missing/future/regressed/stale driver times and IOPS/reported disagreement each log their specific reason. Repeated snapshots up to 60 seconds old (roughly three normal driver updates) are usable. The grace clock uses the trusted driver snapshot age rather than repeated read times. Raw capacity revisions and legacy nested SoC do not participate in threshold validation.

During the grace period the previous policy is retained and leases remain bounded by the existing 120-second OS timeout. At grace expiry the controller releases inhibition without latching Automatic Management off, retries on the normal interval and resumes threshold evaluation on a reliable sample. Explicit disabling/disconnection and assertion faults retain their cleanup paths. Host tests use simulated time to cover transient rejection, retained inhibition, no threshold decisions from rejected high or low values, grace expiry and automatic recovery, plus the existing renewal regression. The capture before installation showed the old measurement error latched despite a usable 100% system reading. Management was disabled for replacement and aggregate ChargeInhibit was zero.

Installed signed controller matched staged cksum 4131281834 (54320 bytes). Final state was disabled, held=0, ChargeInhibit zero and observed current +409 mA. Configuration stayed 40/65/30. The two measurement regressions and the renewal regression passed. Rollback is /var/root/ipadcharge-grace-fix.aBQALe/rollback.tar.gz.
