# Data model

What the display shows, in two parts that are sent separately:

- the **dataset**: the fixed list of every line the screen can show. The lines stand for physical things in the
  house (doors, windows, lights), so it changes rarely (a device added or renamed in HA) and is synced only
  when its hash differs;
- the **view**: which of those lines are active right now. It changes often and is sent on every wake, in one
  Zigbee frame.

How they travel over Zigbee is in [zigbee.md](zigbee.md#input-ha-to-device); how HA builds them is in
[home-assistant.md](home-assistant.md).

## Dataset

```json
{
  "hash": 4821377,
  "lines": [ 
    "02|Teraszajtó|nyitva",
    "04|Háló ablak|nyitva",
    "0D|Nappali lámpa|be",
    "27|Mosogató|tócsa"
  ]
}
```

- `lines`: **at most 32** entries (`DATASET_MAX_LINES`); the position is the line's **index** (0-31),
  which is its bit in the view. The order is the display order, so HA puts the most important lines first.
  Text is **UTF-8**, **at most 64 bytes** (`LINE_MAX_BYTES`): HA cuts it at a character boundary. A
  Hungarian accented letter takes 2 bytes, so a line holds 32 to 64 characters. On the wire a line longer than
  26 bytes comes in up to 3 parts. The device replaces invalid UTF-8 and control characters with `?`.
- `hash`: **24-bit**, chosen by HA, identifying the ordered list. **0 is reserved** for "no dataset" and never
  used. The device stores and echoes it; it never computes it. A changed text, a changed order or a new line
  gives a new hash, and HA resyncs.
- The device keeps the accepted dataset in NVS (about 2.1 KB) and exposes its hash as `dataset_hash`.

### Line format

`II|name|state`. `II` is the line icon's id, 2 hex digits ([Line icons](#line-icons)); `name` is drawn in
bold, `state` (one or two words, may be empty) right-aligned ([display.md](display.md#house-screens)). HA cuts
the name so the line fits 64 bytes; the panel cuts what does not fit its row with "…". There is no other
format: a line that does not start with 2 hex digits and `|`, or has no second `|` or an empty name, is drawn
as "??? ???" with the fallback icon; an unknown icon id only gets the fallback icon.

### Line icons

Material Design Icons 7.4.47 (the set HA uses). **The table is append-only**: HA's templates use the ids, so an
entry is never moved or removed; new icons are added at the end (`LINE_ICONS` in `tools/gen_bitmaps.py`, then
regenerate, see the `regen-bitmaps` skill). Most are not used yet; they are in the firmware so new kinds of
lines need no reflash. The ids HA uses today: [home-assistant.md](home-assistant.md#dataset).

| Id | Icon | Id | Icon | Id | Icon | Id | Icon |
|---|---|---|---|---|---|---|---|
| 00 | alert-circle (fallback) | 39 | trash-can | 72 | transmission-tower-off | AB | disc-player |
| 01 | dots-horizontal (overflow) | 3A | mailbox | 73 | solar-power | AC | headphones |
| 02 | door-open | 3B | battery-low | 74 | solar-panel | AD | radio |
| 03 | door-sliding-open | 3C | wifi-off | 75 | battery | AE | volume-high |
| 04 | window-open | 3D | television-ambient-light | 76 | battery-outline | AF | gamepad-variant |
| 05 | window-shutter-open | 3E | floor-lamp | 77 | battery-charging | B0 | controller |
| 06 | garage-open-variant | 3F | window-open-variant | 78 | hvac | B1 | microsoft-xbox |
| 07 | gate-open | 40 | garage-open | 79 | ceiling-fan | B2 | sony-playstation |
| 08 | lock-open-variant | 41 | boom-gate-up | 7A | air-purifier | B3 | nintendo-switch |
| 09 | shield-off | 42 | blinds-open | 7B | thermostat | B4 | monitor |
| 0A | shield-home | 43 | blinds | 7C | thermometer-high | B5 | desktop-tower-monitor |
| 0B | motion-sensor | 44 | blinds-horizontal | 7D | thermometer-low | B6 | desktop-tower |
| 0C | cctv | 45 | blinds-vertical | 7E | home-thermometer | B7 | laptop |
| 0D | lightbulb-on | 46 | curtains | 7F | sun-thermometer | B8 | tablet |
| 0E | ceiling-light | 47 | roller-shade | 80 | snowflake-thermometer | B9 | cellphone |
| 0F | lamp | 48 | lock-open | 81 | mushroom | BA | router-wireless |
| 10 | led-strip-variant | 49 | lock-smart | 82 | gauge | BB | server |
| 11 | power-plug | 4A | key | 83 | smoke-detector | BC | nas |
| 12 | television | 4B | safe | 84 | smoke | BD | check-network-outline |
| 13 | remote | 4C | shield | 85 | pipe-leak | BE | weather-sunny |
| 14 | speaker | 4D | bell | 86 | pipe-valve | BF | white-balance-sunny |
| 15 | fan | 4E | bell-ring | 87 | home-flood | C0 | weather-partly-cloudy |
| 16 | air-conditioner | 4F | alarm-light | 88 | shower | C1 | weather-cloudy |
| 17 | air-humidifier | 50 | doorbell | 89 | shower-head | C2 | weather-rainy |
| 18 | radiator | 51 | home | 8A | bathtub | C3 | weather-snowy |
| 19 | heat-pump | 52 | account | 8B | hot-tub | C4 | weather-hail |
| 1A | fireplace | 53 | account-multiple | 8C | toilet | C5 | weather-lightning |
| 1B | stove | 54 | walk | 8D | robot-vacuum-variant | C6 | weather-lightning-rainy |
| 1C | iron | 55 | radar | 8E | vacuum | C7 | weather-fog |
| 1D | coffee-maker | 56 | lightbulb | 8F | mower | C8 | weather-night |
| 1E | kettle | 57 | lightbulb-multiple | 90 | microwave | C9 | weather-windy-variant |
| 1F | printer | 58 | lightbulb-group | 91 | toaster | CA | umbrella |
| 20 | washing-machine | 59 | lightbulb-spot | 92 | toaster-oven | CB | sprinkler |
| 21 | tumble-dryer | 5A | ceiling-light-multiple | 93 | grill | CC | watering-can |
| 22 | dishwasher | 5B | ceiling-fan-light | 94 | pot-steam | CD | grass |
| 23 | robot-vacuum | 5C | chandelier | 95 | coffee | CE | sprout |
| 24 | robot-mower | 5D | track-light | 96 | fridge-variant | CF | leaf |
| 25 | ev-station | 5E | spotlight-beam | 97 | hair-dryer | D0 | flower |
| 26 | car | 5F | desk-lamp | 98 | printer-3d | D1 | flower-tulip |
| 27 | water | 60 | floor-lamp-torchiere | 99 | kodi | D2 | tree |
| 28 | faucet | 61 | wall-sconce | 9A | cast | D3 | shovel |
| 29 | valve | 62 | wall-sconce-round | 9B | cast-connected | D4 | greenhouse |
| 2A | water-pump | 63 | vanity-light | 9C | google-chrome | D5 | water-well |
| 2B | water-boiler | 64 | outdoor-lamp | 9D | television-classic | D6 | barrel |
| 2C | sprinkler-variant | 65 | coach-lamp | 9E | remote-tv | D7 | car-electric |
| 2D | pool | 66 | led-strip | 9F | set-top-box | D8 | bicycle |
| 2E | fridge | 67 | light-switch | A0 | projector | D9 | timer |
| 2F | snowflake | 68 | string-lights | A1 | projector-screen | DA | clock |
| 30 | thermometer | 69 | pine-tree | A2 | movie | DB | wrench |
| 31 | water-percent | 6A | power | A3 | filmstrip | DC | glass-fragile |
| 32 | weather-pouring | 6B | power-socket-eu | A4 | play | DD | brightness-7 |
| 33 | weather-windy | 6C | toggle-switch | A5 | music | DE | vibrate |
| 34 | smoke-detector-variant | 6D | toggle-switch-variant | A6 | music-note | DF | package-up |
| 35 | fire | 6E | flash | A7 | speaker-multiple | E0 | checkbox-marked-circle |
| 36 | molecule-co | 6F | lightning-bolt | A8 | speaker-wireless | E1 | square-outline |
| 37 | molecule-co2 | 70 | meter-electric | A9 | soundbar | E2 | arrow-right |
| 38 | gas-burner | 71 | transmission-tower | AA | audio-video | | |

What is in the set (an id has 2 hex digits, so at most 256 icons fit):

- HA's default icons for the active state of binary sensors are all in, so a new rule needs no flash.
- No alert markers (`fridge`, not `fridge-alert`): the device is an alert device already.
- No closed or off shapes (`garage`, `lock`): a line is shown only while something is open, on or wrong, so a closed
  drawing says the opposite.
- An outline icon is in only when it has no filled version in the set or looks different (`battery-outline`). HA's
  templates show the filled one for the others ([home-assistant.md](home-assistant.md#dataset)).

## View

```json
{ 
  "ds": 4821377,
  "bits": 5,
  "id": 9871234,
  "time": 1793112720
}
```

- `ds`: the dataset hash the bits refer to. The device accepts the view only if `ds` equals its stored
  `dataset_hash`; otherwise it is **out of sync** and keeps its stored view ([zigbee.md](zigbee.md#view-push)).
- `bits`: bitfield over the dataset, bit *i* set = line *i* is active. 0 = *All OK*.
- `id`: **24-bit**, chosen by HA, identifying `ds` + `bits`. **Not 0**. The device echoes it as
  `shown_view_id` when the view is on the panel; it never computes it. The time is **not** part of the id: a
  new time alone must not look like new content.
- `time`: local wall-clock time as seconds since 1970-01-01, i.e. HA's Unix time plus its UTC offset. The
  device stores it with the view but does not draw it (the [staleness flag](#staleness-flag) shows freshness
  instead). 0 = unknown. Currently unused.

The device stores the text of the shown view's active lines (with the id and the time), not only the bits. A new
dataset therefore never changes the shown lines by itself: the old lines stay until a view for the new dataset arrives
(HA sends one right after the sync). How many of them fit is the screen's business
([display.md](display.md#house-screens)).

## Staleness flag

The viewer must see at a glance whether the screen is current, without working out how old a time is. So an
inverted `sync` badge is drawn over the top-right corner while the view is **stale**, and nothing otherwise
([display.md](display.md#house-screens)).

- Every received view (new content, or the same `id` again) is valid for `VIEW_VALID_MS` (8 s): the device
  stores the deadline `valid_until_us` = now + 8 s (`main/app/view_freshness.c`). Stale means now > the
  deadline. An out-of-sync or incomplete view does not count.
- "Now" is the RTC counter (`esp_rtc_get_time_us()`): monotonic, it keeps counting through deep sleep and a
  software restart. The deadline lives in RTC memory (`RTC_NOINIT_ATTR`), which survives the same, so no flash
  writes. After a power-on or brownout reset (the counter starts at 0 again), or when the stored deadline is
  implausibly far ahead, it is cleared: stale.
- HA pushes the view on every wake, on every change while the device is awake, and **every 5 s while it is
  awake**. The periodic push is the liveness signal: if HA, Z2M or the radio path stops, the badge appears at
  most 8 s after the last view. A lost change push is repaired by the next periodic push.
- At boot the stored view is normally stale, so the boot screen has the badge and the wake push removes it.
- The flag is redrawn when it flips: the state loops call `display_wait_ms()` every 20-100 ms, which redraws
  when the flag differs from what was drawn. No timer.
- SHUTDOWN draws the flag as it is at that moment; the sleep screen keeps it until the next wake, so a wake
  that ended without fresh data sleeps with the badge.
- A view with the same `id` as the shown one changes nothing on the screen apart from the flag, and is
  acknowledged with `shown_view_id` like any other.

## State exposed by the device

The device reports `awake`, `shown_view_id`, `dataset_hash` and `wake_count`, next to the battery and occupancy
([zigbee.md](zigbee.md#state-device-to-ha)). Two of them double as acknowledgements: `shown_view_id` after a
store acknowledges a view push, and `dataset_hash` after a store acknowledges a dataset sync.
