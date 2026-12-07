# Status and roadmap

## Status

As of 2026-12-02, the device is assembled on its PCB, in its enclosure and on its battery, and is being evaluated at
its final location at the entrance. It works end to end:

- **Real**: the e-paper driver and the designed screens, the PIR and the pair button, the state machine, deep
  sleep with wake on D0 / D1, Zigbee (pairing, rejoin, reports, view and dataset writes), the Z2M converter,
  the HA templates and push automation, and the battery measurement on D2 with the confirmed low-battery report
  (tested by pulling the divider during a wake and before one).
- **USB sense** on the XIAO's MTDO pad (GPIO7) is real too, and wakes LOW_BATTERY
  ([firmware.md](firmware.md#battery-and-usb-power)). The console can still override the voltage and USB power
  for bench tests.
- **On the PCB**, the battery reading and the USB sense are checked
  ([hardware.md](hardware.md#power-and-battery)).

## Open questions

- **Q1 Rejoin time over many wakes.** 1.4-1.5 s after boot in the deep-sleep test (31 wakes). A rejoin after a
  long sleep works ([behaviour.md](behaviour.md#deep-sleep)); its time, and the time end to end (wake to view on
  screen), are still to measure. `join_time_ms` would make it visible in HA.
- **Q2 Retained RAM across `esp_restart()`.** Fine across deep sleep on the C6, unverified across a software
  restart. Only matters for flash wear, not for correctness.
- **Q4 OTA.** The OTA client cluster is declared, so the cluster list never changes; the partition table (two
  app slots in 2 MB) is a later, USB-flashed change.
- **Q6 `NWK_TABLE_FULL` (parked).** The coordinator sometimes refuses Z2M's route discovery to the device with
  `ZDO extRouteDisc ... 0xc7: NWK_TABLE_FULL` (Z-Stack's route request table), and Z2M then drops the write: 2 of
  39 wakes on the rev 6 bench. Possibly caused by the test resetting the device every ~10 s; to check at a normal
  wake rate. `VIEW_WAIT_MS` plus HA's resend cover it meanwhile.
- **Q7 HA's awake gate closes after 90 s.** The gate in the push automation
  ([home-assistant.md](home-assistant.md#push-automation)) relies on `awake` being "last reported" less than
  90 s ago. HA's MQTT entities do not write an unchanged value, so the heartbeat never updates `last_reported`.
  The gate closes 90 s after `awake` turned on. In a longer wake (PIR held), the tick pushes stop, and the stale
  badge comes back about 8 s later and stays until sleep. Seen on 2026-12-07 at 17:10: the pushes stopped at
  17:11:30, but the device slept at 17:13:24. Possible fix: a "last heard" time from a trigger-based template
  sensor on the device's MQTT topic.

(Q3, the converter question, and Q5, rx-on-when-idle vs polling, are settled: [history.md](history.md).)

## Remaining checks

- The frame counter survives deep sleep (the SDK should persist it).
- End-to-end latency from a wake to the view on screen, including HA's own delay before its push.
- Over the coming weeks: the lost first write after a wake stays rare with the 10 s end device timeout
  ([wake delivery bench](research/wake-delivery-bench.md#writes-lost-right-after-a-restart)).
- No BUSY hang on the PCB: its soldered display GND should fix them ([hardware.md](hardware.md#busy-hang)).
- The sleep current, measured on the battery.
- The panel module is off in deep sleep, because RST low cuts its supply
  ([hardware.md](hardware.md#power-and-battery)): about 0 V at the RT9193's VIN (pin 1) and EN (pin 3), or about
  0 uA in series with the module's VCC wire (short the meter while the board is awake: a refresh draws mA).

## Future work

**Reserved attributes** (0xFC8A; append-only ids, so they can be added without a re-pair; each also needs a line
in the converter):

| Id | Name | Type | Meaning |
|---|---|---|---|
| 0x0010 | `join_time_ms` | uint16 | boot to joined of the latest wake (Q1) |
| 0x0011 | `wake_reason` | enum8 | 0 cold boot, 1 PIR, 2 pair button, 3 other / unknown |
| 0x0012 | `last_awake_s` | uint16 | duration of the previous wake cycle, for battery life insight |
| 0x0013 | `battery_mv` | uint16 | in use: the exact battery voltage |
| 0x0014 | `panel_error` | enum8 | 0 ok, 1 panel init failed, 2 refresh failed, 3 BUSY timeout |

`panel_error` 1 would make a panel that fails at boot visible in HA. Today that wake ends without its reports
([behaviour.md](behaviour.md#failure-modes)), so HA sees at most `awake` false from the goodbye, and no
`wake_count`.

**Panel recovery** (once the hang's cause is fixed or its rate is known to be acceptable): on a BUSY timeout,
`epaper_init()` + `epaper_clear()` + redraw (about 1.5 s), with the timeout cut to about 2 s (a refresh takes
470 ms), and count recoveries in the log or in `panel_error`.

**Panel optimizations**:
- Skip the final clean refresh at SHUTDOWN when no partial update happened since the last one.

**Screens rendered on the PC.** Build the screen code (`main/screen/`: `status_screen.c`, `render.c`,
`bitmap_text.c`, `bitmaps.c`, `framebuffer.c`, with `main/app/screen_content.c`, `main/data_model.c` and
`main/util/utf8.c`; of ESP-IDF only the error codes, through `main/panel/panel.h`, which need a stub) for the PC,
render each [mockup](uispec/ui-spec.md)'s content to PNG, and write a mockup | firmware | diff image per screen. A
layout change could then be checked without flashing, and a new screen designed as a firmware change. Needs a C
compiler for the PC (e.g. MinGW-w64); the sample content now in `sample_screens_dump()` would move to a file both
builds share.

**Grey levels.** The panel (Waveshare 4.2" V2, SSD1683) has a 4-level grey mode in Waveshare's driver
(`Init_4Gray` / `display_4Gray`); the firmware and the [UI spec](uispec/ui-spec.md#panel) use 1 bit today. Grey
could anti-alias the text and icons, and de-emphasise the separators. To check first:
- that it works on our panel with our driver ([hardware.md](hardware.md#e-paper-panel));
- refresh: Waveshare's 4-grey path uses a full refresh only, while every redraw is a partial refresh today
  (about 470 ms, no flashing; [display.md](display.md#refresh-policy));
- memory: 2 bits per pixel doubles the framebuffer to 30 KB;
- glanceability: *All OK* must stay the only large black shape, so grey stays out of large areas.

The mockups would move to 4 levels as well (`tools/gen_mockups.py` thresholds to 1 bit today).

**Poll slower when no write is expected.** The device polls its parent every 50 ms for the whole wake
([zigbee.md](zigbee.md#frame-size-and-polling)): about 20 polls a second, each a radio transmit and a short
receive. Fast polling matters only while frames come quickly: from the rejoin until the wake's view lands, and
during a dataset sync (parts 100 ms apart). Between them HA sends one view write every 5 s, and a poll of about
0.5 s would still deliver it well within `VIEW_VALID_MS` (8 s). Measure first: the awake current at 50 ms and at
500 ms (the CPU stays on while awake, as power management is off, so the gain may be small). If it is worth it:
- poll fast after the rejoin and on every `ds_entry` until the commit, slowly otherwise (the SDK has a fast poll
  interval setting next to the keep-alive: check how they combine);
- a slow poll also delays Z2M's confirmations, so the goodbye at SHUTDOWN takes longer;
- stay well below the parent's queue expiry (about 7.7 s), or queued frames are dropped.

**OTA** firmware updates (Q4). A friendlier converter `toZigbee` (one `view` message, one `dataset` message).

**Hold view writes in Z2M while asleep** (only if the wake push turns out too slow once deployed). HA would send
every view change, asleep or not, and zigbee-herdsman would deliver it on the next frame from the device (the
device announce, about 0.5 s after the reboot, before the wake counter). That saves maybe 0.5-1 s per wake. From
the herdsman source (checked 2026-10-29): a write whose delivery fails is queued and sent on the device's next
message, and a newer write to the same attributes replaces the queued one (`keep-command`), but only if the
device's `pendingRequestTimeout` is > 0, which herdsman sets only for Poll Control devices or a known check-in
interval; for ours it is 0 and the write is just lost. Needed:
- the converter sets `pendingRequestTimeout` (e.g. 1 day) on every Z2M start (it is not persisted);
- the automation sends view changes without the `awake` gate, and without the ack wait and resends while asleep
  (otherwise each change blocks the queued automation for 3 x 20 s and delays the next wake push);
- dataset writes get `options: {sendPolicy: 'immediate'}` in the MQTT `write` (Z2M passes `options` through):
  every `ds_entry` part writes the same attribute 0x0030, so queued parts would replace each other.

Drawbacks: every change while asleep puts a frame in the parent's indirect queue for about 8 s before it fails
and is held (the small-router overflow of [research](research/zigbee-payload.md#22-aps-fragmentation-zigbee-pro-optional-feature)),
and the display sleeps most of the time while lights change often; Z2M logs a failed send per change while
asleep and a "superseded" error per replaced write; writes would land during BOOT / REJOIN, an untested firmware
path; and the wake push still sends the view again with the new time, so a wake gets two refreshes.
