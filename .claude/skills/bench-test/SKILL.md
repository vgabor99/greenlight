---
name: bench-test
description: "Test the greenlight board on the bench - read its serial log, override the battery voltage / USB power over the console, reset it, send view/dataset writes through Zigbee2MQTT, run tools/paced_write_test.py, capture real wakes with tools/push_capture.py and Z2M's log, or make it factory new. Use whenever a task needs the device's serial output, a test on the real hardware, writes sent to the device, or how HA's pushes fare on real wakes."
---

# Bench testing

The board is on COM5 (Windows). The port is exclusive: one process at a time, and close any IDF monitor or
gdb session first. `idf.py monitor` needs a TTY, so read the log with `tools/console.py` (or a pyserial script
with `dtr=False, rts=False`, so opening the port doesn't reset the board). The IDF venv's Python has pyserial:
`C:\Espressif\tools\python\v6.1\venv\Scripts\python.exe`.

## Know the board's sleep state first

- With real deep sleep, a sleeping board has no USB: it cannot be flashed, reset or read over USB. Wake it
  first (PIR or pair button), or BOOT + RESET.
- After a deep-sleep wake no log reaches the PC at all, although COM5 comes back and opens. A boot after a USB
  reset logs normally. Watch real wakes in HA instead (`sensor.gf_lobby_greenlight_wake_count`,
  `binary_sensor.gf_lobby_greenlight_awake`), or capture them with `tools/push_capture.py` (below).
- For autonomous testing build with the simulated sleep: `idf.py -DSIM_SLEEP=1 build` (wait for D0/D1, then
  `esp_restart()`): USB, the log, the console and resets keep working. `-DSLEEP_TIMER_S=N` adds a timer wake.
  Both are cached by CMake: build with `=0` to switch back, and say so when handing the board back.

## Serial console: tools/console.py

Log monitor and command sender in one process (because COM5 is exclusive); reconnects when the board restarts.

```
python tools/console.py [PORT] [--reset] [--send CMD]... [--for SECONDS] [--log FILE]
python tools/console.py --send "bat 3450" --send "20:usb 1" --for 40
```

- `--reset`: reset the board first (RTS, like esptool): a wake without pressing a button. Only on an awake board.
- `--send "SECONDS:CMD"` sends CMD that many seconds after the start; plain `--send "CMD"` right away.
- Console commands: `bat <mV>` (2500-4500) overrides the measured battery voltage, `bat 0` goes back to the
  measurement; `usb 0|1` overrides the sensed USB power, `usb auto` senses again; `bat` / `usb` alone print
  them. Both persist in NVS: set `bat 0` and `usb auto` after a test. With the cable in, USB is sensed and a
  low battery never counts: use `usb 0` for low-battery tests with the log. `vbat` measures and logs (D2: pin and VBAT mV). Low battery is below 3500 mV; while
  latched it needs 3700 mV or `usb 1` (docs/behaviour.md#low-battery).
- Low-battery test without the console: pull the BAT side of the divider, not the D2 wire (a floating pin reads
  anything). The latch is set only once Z2M confirms the report; check
  `binary_sensor.gf_lobby_greenlight_battery_low` in HA. Or with no wiring at all: `bat 3400` with the cable
  in, then unplug: LOW_BATTERY deep-sleeps, and plugging the cable in again wakes it (`wake_count` in HA). To recover, reconnect it and reset. A meter with a 1 MΩ input reads the divider's halves low.

## Writes through Zigbee2MQTT

Before sending any view or dataset write:

1. Start a serial logger in the background first, and report a verdict per write from it.
2. Take the current dataset hash from the device (the boot line of the serial log, `boot: ... dataset=xxxxxx`),
   not from an old test log. A view with another hash is just "out of sync".
3. Send one write and check its verdict, then the rest, one at a time (no parallel publishes when spacing
   matters).

Write formats: docs/zigbee.md#input-ha-to-device (topic `zigbee2mqtt/gf_lobby_greenlight/set`). The MQTT account
cannot publish to `<device>/get`, and Z2M state is not retained.

## tools/paced_write_test.py

The dataset + view write test. **The user runs it in their own shell** (it needs the MQTT credentials):

```
set MQTT_USER=... & set MQTT_PASS=...        (MQTT_HOST defaults to 192.168.0.32)
%TEMP%\gl_test\venv\Scripts\python tools\paced_write_test.py ROUNDS [SPACING_MS] [GAP_S] [--reset-each] ...
```

Modes (full list in the script's docstring): `--reset-each` (the real wake path), `--resync-each` (new dataset
every round), `--oos` (out of sync), `--same` (same view id), `--no-view` (expects `VIEW_WAIT_MS`), `--hu` /
`--hu-long` (accented, multi-part lines), `--drop-part` (expects a rejected commit). Logs go to
`%TEMP%\gl_test\paced_write_test_<date>_<time>.log`. `--reset-each` needs an awake board (or `SIM_SLEEP`).
Record notable results in docs/research/wake-delivery-bench.md.

**Turn HA's push automation off for the test** and on again afterwards: ha-mcp's
`ha_config_set_automation(entity_id="automation.greenlight_push", enabled=false)` (load the `home-assistant-profile`
skill first, as for any HA call). Otherwise, once the test dataset replaces HA's, HA runs its own dataset sync on
every wake. Its writes queue in Z2M ahead of the test's view, so rounds time out or come late, and `--reset-each`
cuts each of HA's syncs short, so its commits are rejected. After turning it back on, wake the board once: HA then
syncs its own dataset back, and the screen shows the real house status again.

If the venv's imports fail (`No module named ...`), a clean-up of `%TEMP%` has removed its files: recreate it with
`python -m venv --clear %TEMP%\gl_test\venv` and install `paho-mqtt==2.1.0 pyserial==3.5`.

## Real wakes: tools/push_capture.py

Real deep-sleep wakes leave no serial log. To see how HA's pushes fare, capture MQTT instead. **The user runs it in
their own shell** (it needs the MQTT credentials; PowerShell):

```
$env:MQTT_USER = "..."; $env:MQTT_PASS = "..."
& "$env:TEMP\gl_test\venv\Scripts\python.exe" tools\push_capture.py 20       # minutes; Ctrl+C stops earlier
```

It logs HA's pushes, the device's reports and Z2M's log lines about the device to
`%TEMP%\gl_test\push_capture_<date>_<time>.log`. `python tools/push_capture.py --summary [LOG]` prints one line per
wake: when the view landed after the wake push (about 0.2-0.4 s when fast), and `STALL` when the push was lost and
Z2M's recovery delivered it after about 6 s. Check doubtful wakes in the log. The MQTT tool cannot do this: Z2M's log topic carries every device's publishes, far too many to read.

Z2M's debug lines (route discovery, `Node relation`, the raw Z-Stack frames) are only in its log file, in LXC 102
on the Proxmox host. The user pulls them; give them the commands:

- The container's clock is **UTC**: convert the capture's Budapest times.
- Logs are in `/opt/zigbee2mqtt/data/log/<start time>/` (`log.log`, `log1.log`, `log2.log`). At debug level a file
  fills in about 30 minutes and only three are kept: pull a window within about an hour.
- Cut windows with `awk -F'[][]' '$2>="2026-12-07 16:33:35" && $2<="2026-12-07 16:33:51"'` over the files; use
  `grep -a` (the files contain binary bytes). Bring them over with `pct pull 102 ...` on the host, then `scp`.
- The device's network address is in its `Device announce` line. The parent of each wake is in the raw frames:
  `tcDeviceInd` (`[254,len,69,202,...]`: device address, IEEE, parent address) and `srcRtgInd`
  (`[254,len,69,196,...]`: device address, relay count, relays; the first relay is the parent).

## Factory-new device

```
python -m esptool --chip esp32c6 -p COM5 erase-region 0x9000 0x6000
```

Erases NVS: the network, dataset, view, wake counter and battery override. Remove the device in Z2M too
before re-pairing for a clean start.
