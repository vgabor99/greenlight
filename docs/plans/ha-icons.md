# Plan: match Home Assistant's icons

**Status: the icon list is final.** The package that reads HA's defaults is in HA for a test, and nothing uses it yet.
The firmware with the new icons is built, but not flashed. `greenlight.jinja` is unchanged. When all is done, the facts move to the design files and this folder is
deleted.

**Goal.** A line on the panel shows the icon that HA shows for the same entity. This stays true when HA changes its
default icons, as far as the glyphs in the firmware allow.

Two parts, which can be reviewed separately:

1. [HA's default icons](#part-1-has-default-icons): read them from HA instead of copying them by hand.
2. [The icon set](#part-2-the-icon-set): add one large batch of glyphs, because each batch needs a USB flash.

## Part 1: HA's default icons

### The problem

Templates only see an icon that is set on the entity. The icon HA derives from the domain and device class is added
by the browser. `greenlight.jinja` has its own copy of those defaults, and the copy is out of date:

| Line | HA 2026.12.3 | Panel today |
|---|---|---|
| window | `window-open-variant` | `window-open` |
| lock | `lock-open` | `lock-open-variant` |
| light | `lightbulb` | `lightbulb-on` |
| alarm, unknown state | `shield` | `shield-off` |
| door, leak, problem, alarm off, remote | the same | the same |

### Which icon a line gets

The first one that the firmware has:

1. the icon set on the entity;
2. **new:** HA's default icon for the line's problem state;
3. the rule's own icon in `greenlight.jinja`, as today.

Steps 1 and 2 first look for the exact name. If the firmware does not have it, they try it without `-alert` (as today),
then without `-outline` (new), then without both. The exact name wins, so `battery-outline` keeps its own drawing.

Air conditioners skip step 2: their device class is `power`, so HA's default is only a plug.

### Isolation: one new file

Everything about **how** the defaults are read is in a new package, `ha/packages/greenlight_default_icons.yaml`:

| Piece | Job |
|---|---|
| `sensor.greenlight_default_icons_source` (`command_line`) | reads HA's `icons.json` files and prints a small JSON map |
| `sensor.greenlight_default_icons` (trigger-based template) | checks the map and keeps the last good value |

The rest of Greenlight knows only this contract:

> `sensor.greenlight_default_icons` has an attribute `icons`: a map from a key to an icon name without `mdi:`. Any key
> may be missing, and the whole attribute may be missing.

```json
{
  "binary_sensor.window": "window-open-variant",
  "binary_sensor.door": "door-open",
  "binary_sensor.lock": "lock-open",
  "binary_sensor.moisture": "water",
  "binary_sensor.problem": "alert-circle",
  "light": "lightbulb",
  "remote": "remote",
  "alarm_control_panel.disarmed": "shield-off",
  "alarm_control_panel.unknown": "shield"
}
```

In `greenlight.jinja`, one small macro (`greenlight_default_icon(key)`) reads the attribute, and nothing else does. If
HA changes how it stores the icons, only the package file changes.

### Reading the icons

HA keeps the defaults in `homeassistant/components/<domain>/icons.json`, inside its own installation. The command is a
short Python script that:

- finds the folder through the installed `homeassistant` package, so no path is written down;
- reads the four domains one by one, so a problem in one file does not lose the others;
- takes the icon of the line's problem state, or the domain's default if that state has none;
- prints only the keys above.

It runs when HA starts, then once a day. An HA update always restarts HA, so a new default is seen at once.

Other ways to get them, not chosen:

- the `frontend/get_icons` WebSocket command, which the browser uses: it is the closest to an official interface, but
  templates and `command_line` cannot call it without a token;
- the same files on GitHub: needs internet access, and must follow the installed version.

### When something fails

No failure may stop the dataset, the view or the push automation. At worst, an icon differs.

| Failure | Result |
|---|---|
| The command fails, times out or prints no valid JSON | the last good map stays |
| One file or key is missing, or its value is not an `mdi:` name | the other keys are updated, this one keeps its last good value |
| HA restarts | the last good map is restored |
| It never worked (first install), or the package is missing | every line uses the rule's own icon, as today |
| HA's new default is not in the firmware | the rule's own icon, and the name is listed as missing (below) |

If a map changes an icon, the dataset hash changes and the normal dataset sync runs once.

**Missing icons.** `sensor.greenlight_dataset` gets an attribute `missing_icons`: the names that HA uses on watched
entities and the firmware does not have. It shows when a new batch is worth a flash.

### Not covered

- An icon that an integration defines for its own entities (its `translation_key`): templates cannot see the key.
- Icons that follow the state: a line has one fixed icon, for its problem state.

### Tested on the live HA (2026-12-26, HA 2026.12.3)

| Test | `sensor.greenlight_default_icons` |
|---|---|
| Normal run after an HA restart | all 9 icons, as in the map above |
| The command fails (exit code 3) | keeps all 9 |
| The templates are reloaded while the command fails | all 9 restored |
| The command prints no JSON | keeps all 9 |
| The command prints 2 changed keys only | those 2 change, the other 7 stay |
| The real command is back | all 9 correct again |

The dataset hash was the same before and after the HA restart. The first `command_line` sensor needed that restart;
after that, `command_line.reload` is enough.

Still to check:

- the saved map after an HA restart while the command fails (a template reload restores it);
- once the dataset uses the map: the dataset hash during an HA start, with the display awake.

## Part 2: the icon set

### Rules for picking

- **The active state.** A line is on the panel only while something is open, on or wrong, so `window-open-variant` is
  in and `window-closed-variant` is not.
- **HA's own defaults** for active binary sensors are all in, so new rules need no flash.
- **No `-alert` icons**, as today: HA's `smoke-detector-variant-alert` shows `smoke-detector-variant`.
- **Ids are append-only.** The 63 icons of today keep their ids. New ones follow from `3F`, in the order below.

In the sheets, each icon is what the generator makes for the panel: 30 px, 1 bit, enlarged to double size. **White** =
in the firmware today, with its id. **Green** = proposed.

| | Icons |
|---|---|
| In the firmware today | 63 |
| New | 164 |
| **Total** | **227 of 256** |
| Free for later | 29 |

The new icons add about 14 KB to the firmware. About 380 KB of the app partition is free.

### Windows, doors, gates and shutters

![Windows, doors, gates and shutters](ha-icons/openings.png)

- Today: `door-open` `door-sliding-open` `window-open` `window-shutter-open` `garage-open-variant` `gate-open`
- New: `window-open-variant` `garage-open` `boom-gate-up` `blinds-open` `blinds` `blinds-horizontal` `blinds-vertical` `curtains` `roller-shade`

### Locks, security and presence

![Locks, security and presence](ha-icons/security.png)

- Today: `lock-open-variant` `shield-off` `shield-home` `motion-sensor` `cctv`
- New: `lock-open` `lock-smart` `key` `safe` `shield` `bell` `bell-ring` `alarm-light` `doorbell` `home` `account` `account-multiple` `walk` `radar`

### Lights

![Lights](ha-icons/lights.png)

- Today: `lightbulb-on` `ceiling-light` `lamp` `led-strip-variant` `television-ambient-light` `floor-lamp`
- New: `lightbulb` `lightbulb-multiple` `lightbulb-group` `lightbulb-spot` `ceiling-light-multiple` `ceiling-fan-light` `chandelier` `track-light` `spotlight-beam` `desk-lamp` `floor-lamp-torchiere` `wall-sconce` `wall-sconce-round` `vanity-light` `outdoor-lamp` `coach-lamp` `led-strip` `light-switch` `string-lights` `pine-tree`

### Plugs, power and batteries

![Plugs, power and batteries](ha-icons/power.png)

- Today: `power-plug` `ev-station` `battery-low`
- New: `power` `power-socket-eu` `toggle-switch` `toggle-switch-variant` `flash` `lightning-bolt` `meter-electric` `transmission-tower` `transmission-tower-off` `solar-power` `solar-panel` `battery` `battery-outline` `battery-charging`

### Heating, cooling and air

![Heating, cooling and air](ha-icons/climate.png)

- Today: `fan` `air-conditioner` `air-humidifier` `radiator` `heat-pump` `fireplace` `snowflake` `thermometer` `water-percent` `smoke-detector-variant` `fire` `molecule-co` `molecule-co2`
- New: `hvac` `ceiling-fan` `air-purifier` `thermostat` `thermometer-high` `thermometer-low` `home-thermometer` `sun-thermometer` `snowflake-thermometer` `mushroom` `gauge` `smoke-detector` `smoke`

### Water

![Water](ha-icons/water.png)

- Today: `water` `faucet` `valve` `water-boiler` `pool`
- New: `pipe-leak` `pipe-valve` `home-flood` `shower` `shower-head` `bathtub` `hot-tub` `toilet`

### Household devices

![Household devices](ha-icons/household.png)

- Today: `stove` `iron` `coffee-maker` `kettle` `printer` `washing-machine` `tumble-dryer` `dishwasher` `robot-vacuum` `robot-mower` `fridge` `gas-burner` `trash-can` `mailbox`
- New: `robot-vacuum-variant` `vacuum` `mower` `microwave` `toaster` `toaster-oven` `grill` `pot-steam` `coffee` `fridge-variant` `hair-dryer` `printer-3d`

### Media and games

![Media and games](ha-icons/media.png)

- Today: `television` `remote` `speaker`
- New: `kodi` `cast` `cast-connected` `google-chrome` `television-classic` `remote-tv` `set-top-box` `projector` `projector-screen` `movie` `filmstrip` `play` `music` `music-note` `speaker-multiple` `speaker-wireless` `soundbar` `audio-video` `disc-player` `headphones` `radio` `volume-high` `gamepad-variant` `controller` `microsoft-xbox` `sony-playstation` `nintendo-switch`

### Computers and network

![Computers and network](ha-icons/computers.png)

- Today: `wifi-off`
- New: `monitor` `desktop-tower-monitor` `desktop-tower` `laptop` `tablet` `cellphone` `router-wireless` `server` `nas` `check-network-outline`

### Weather

![Weather](ha-icons/weather.png)

- Today: `weather-pouring` `weather-windy`
- New: `weather-sunny` `white-balance-sunny` `weather-partly-cloudy` `weather-cloudy` `weather-rainy` `weather-snowy` `weather-hail` `weather-lightning` `weather-lightning-rainy` `weather-fog` `weather-night` `weather-windy-variant` `umbrella`

### Garden and irrigation

![Garden and irrigation](ha-icons/garden.png)

- Today: `sprinkler-variant` `water-pump`
- New: `sprinkler` `watering-can` `grass` `sprout` `leaf` `flower` `flower-tulip` `tree` `shovel` `greenhouse` `water-well` `barrel`

The valve and pipe icons are under [Water](#water), the robot mower under [Household devices](#household-devices).

### Vehicles and other

![Vehicles and other](ha-icons/other.png)

- Today: `alert-circle` `dots-horizontal` `car`
- New: `car-electric` `bicycle` `timer` `clock` `wrench` `glass-fragile` `brightness-7` `vibrate` `package-up` `checkbox-marked-circle` `square-outline` `arrow-right`

## Decisions

- **No closed or off shapes** (`garage`, `lock`, `window-closed-variant`, ...): the panel lists what is open, so a
  closed drawing says the opposite. An entity with such an icon gets the next step's icon.
- **No glyphs for `-outline` twins.** An outline icon that the firmware does not have shows its filled version
  (`lightbulb-outline` shows `lightbulb`).
- **No more brands** than the ones in [Media and games](#media-and-games).

## Open question

### Cut to make room

![Cut to make room](ha-icons/q4.png)

- Question: `shield-lock-open` `webcam` `doorbell-video` `bell-off` `lightbulb-variant` `lightbulb-fluorescent-tube` `lightbulb-night` `lamps` `floor-lamp-dual` `wall-sconce-flat` `candle` `power-socket` `solar-power-variant` `wind-turbine` `generator-portable` `fuse` `home-battery` `air-filter` `heating-coil` `thermometer-water` `heat-wave` `pipe` `waves` `fridge-industrial` `kettle-steam` `rice` `iron-board` `bed` `sofa` `robot` `blender` `television-play` `movie-open` `video` `amplifier` `controller-classic` `weather-snowy-heavy` `weather-tornado` `windsock` `scooter` `motorbike` `paw`

**Orange** = not in the set. The first draft was larger than 256. These look like another icon at 30 px, or are
unlikely on a "before you leave" list.

**Suggestion: leave them out**, and name the ones you want back.

## Implementation order

1. Agree on this plan and the icon list.
2. Check that HA can read its default icons, and what happens when it fails (done, see part 1).
3. Firmware: `LINE_ICONS`, regenerate, `icons.html`, the id table in [data-model.md](../data-model.md#line-icons). Build
   (done).
4. Flash the display.
5. HA: the id table and the macros in `greenlight.jinja`, then the new package. **Only after the flash**: older
   firmware draws `alert-circle` for an id it does not know.
6. Test the failures above: a broken command, a missing key, no package, an HA restart.
7. Update [home-assistant.md](../home-assistant.md) and the `deploy-ha` skill (one more file), then delete this folder.
