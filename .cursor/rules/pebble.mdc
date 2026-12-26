---
alwaysApply: true
---

## Project Overview

**Arc** — a gabbro (Pebble Round 2) watchface rebuilt from `image.png`, which is exactly
260x260 so every position below is measured, not guessed. C for the watch, PebbleKit JS for
phone-side data. SDK 4.44 / pebble-tool 5.5.0.

Layout (260x260, centre 130,130):

| Element | Geometry | Source |
| --- | --- | --- |
| Time `HH:MM` | x 39..216, y 59..115 | `FONT_TIME_74`, drawn at GRect(0,46,260,80) |
| Date line | x 50..212, y 120..144 | `FONT_DATE_24`, `2026-12-18(金)` / `12/18/2026 (Fri)` |
| Second bar | 6px wide, r=110..128, radial | `sin_lookup`/`cos_lookup`, GColorDarkGray |
| Rim | r=126 outline | GColorLightGray |
| Badges | r=32 at (69,177) (130,211) (190,177) | shoe / battery / weather + value labels |

## Data sources — no plugin project needed

| Slot | Where it comes from | Path |
| --- | --- | --- |
| Steps | the watch itself | `health_service_sum_today(HealthMetricStepCount)`, `Health` in `usesPermissions` |
| Watch battery | the watch itself | `battery_state_service_peek()` → `charge_percent`, plus a bolt over the cell while `is_charging`; drawn above the time |
| Phone battery | built-in `phone/phone_state` | PKJS `subscribeToSource` → `battery_level` (iOS: 5% steps) |
| Weather | built-in `weather/location` | `low` / `high` / `condition_code` → `12~14°C` + icon |
| Solar theme | built-in `weather/location` | `sunrise` / `sunset` as `timestamp`; the watch decides day/night on its own ticks |

The reference's `12~14°C` is today's `low`~`high`. `condition_code` arrives as **longText**
from the built-in plugin, and its codes are `sun`, `partly_cloudy`, `cloudy`, `light_rain`,
`heavy_rain`, `light_snow`, `heavy_snow`, `rain_and_snow`, `unknown`.

Five settings live in the bundled `configPage` (`src/pkjs/config.html`), persisted by PKJS in
`localStorage` and pushed as `date_us` / `theme_mode` / `hand_mode` / `slot0..2` / `temp_unit`:

- **Date layout**: `2026-12-18(金)` or `12/18/2026 (Fri)` — both use slashes.
- **Hide the year** (`hide_year`): drops only the year component, keeping the separators and the
  weekday → `12/18(金)` / `12/18 (Fri)`. Measured effect: the date band shrinks from 157 px to
  95 px wide, staying centred at x=130 with the same 25 px height.
- **Theme**: `0` light, `1` dark, `2` solar (dark between sunset and sunrise), `3` split. One
  `Palette` struct swaps every colour, including the hand, badge outlines and cloud; the battery
  fills keep their own green/orange/red so they read on both. Solar re-evaluates on every minute
  tick.

### Split theme (`theme_mode` 3)

The hour hand is the boundary: the half clockwise-ahead of it is light, the other half dark. At
06:00 that puts light on the left, at 12:00 on the right, at 03:00 below, at 09:00 above.

- `prv_is_dark_side(x, y)` tests `sin(theta)*py + cos(theta)*px <= 0` with theta the hour angle
  clockwise from 12, cached per frame by `prv_update_split()`. No division: the sign is enough.
- **The split is a frame-buffer post-process, not a paint order.** There is no clipping rectangle in
  this SDK (`layer_set_clips` only toggles a layer's own frame), so nothing can restrict a glyph to
  one side of a slanted line. Instead the whole face is drawn with the **light palette only** and
  `prv_remap_dark_half()` then captures the frame buffer and inverts the dark half:
  `graphics_capture_frame_buffer()` → per row `gbitmap_get_data_row_info()` (its `min_x`/`max_x` are
  the round panel's chord) → `data[x] = prv_invert_pixel(data[x])` → `graphics_release_frame_buffer()`.
  Graphics calls do nothing while the buffer is captured, so this must be the last thing in the
  update proc. The boundary is a straight line through the centre, so one division per row yields
  the edge column and each row's remap is contiguous.
- gabbro's frame buffer is **one GColor8 per pixel: bits 7:6 alpha, bits 5:0 the palette index**
  (`GColorWhiteARGB8` = 0xFF, black 0xC0, dark grey 0xD5, light grey 0xEA). The two palettes differ
  in exactly four indices, so `prv_invert_pixel` swaps 63↔0 and 21↔42 and leaves everything else —
  notably the yellow charging bolt — alone. That is why every element (text, rings, icons, the hand)
  inverts for free, including glyphs that straddle the line.
- **Consequence: in split mode nothing may pre-select dark artwork.** `prv_apply_theme()` pins
  `s_pal` to light, `prv_pal_at()` returns light, and `prv_draw_icon()` therefore takes the light ink
  variant — otherwise the remap would invert it a second time.
- **There is no text measurement** (no `graphics_text_size`, no `TextMeasured`), so strings are still
  laid out **one character at a time** by `prv_draw_text()` against advances measured offline from
  the shipped TTFs (time em 74: digit 40, ':' 19 — date em 24: digit 13, '/' 10, '-'/'('/')' 8,
  CJK 24, '%' 22, '~' 13, 'C' 16, '°' 9; badge is date.ttf at em 14, scaled). Digits are tabular in
  both fonts, which is what makes this tractable. This is layout only; colour now comes from the
  remap, not from per-character palette selection.
- **`GTextOverflowModeFill` truncates with an ellipsis** — pebble.h:5122 defines it as "acts like
  GTextOverflowModeTrailingEllipsis". A box exactly as wide as the advance turns any glyph whose
  true advance rounds up (':' at 18.5, '°' at 8.4) into `…`, so every character is drawn into a box
  of `advance + TEXT_BOX_SLACK` and only *positioned* by the advance.
- Both icon ink variants stay resident (`s_icons[2][IC_COUNT]`) for the plain dark theme.
- **Second hand**: `0` none, `1` 30s, `2` 15s, `3` 10s, `4` 5s, `5` every second. Only
  `HAND_SECOND` uses `SECOND_UNIT`; **1..4 wake through `app_timer_register()`**, because
  `TimeUnits` has no sub-minute granularity and skipping draws on `SECOND_UNIT` would not reduce
  wakeups at all. `HAND_NONE` draws no bar and ticks by the minute.
- **Backlight only** (`hand_backlight_only`): when on, the hand is drawn only while
  `light_is_on()` is true, and nothing is scheduled for it while dark — `prv_hand_should_draw()`
  gates both `prv_draw_hand` and `prv_schedule_hand`, and `prv_apply_tick_units()` drops
  `SECOND_UNIT` back to `MINUTE_UNIT` in the dark so a face in a sleeve does not wake once a
  second for a hand nobody can see. `backlight_service_subscribe()` (SDK 4.9+) gives one edge per
  wake; the handler re-applies tick units, reschedules and redraws.
- **Status slots**: `slot0..2` each one of `0` none, `1` steps, `2` phone battery, `3` weather.
  Shown slots are compacted and re-centred on the arc (1 → 0°, 2 → ±30°, 3 → ±52°/0°, r=80).
- **Temperature unit**: `auto` follows the plugin's `numericValue.unit`; `C`/`F` converts. PKJS
  normalises to Celsius internally (`state.source_unit` + `celsius.{low,high}`) and converts at
  send time, so the watch only ever receives display-ready integers plus a unit string.

### The configPage contract (this bit is easy to get wrong)

**Declaring `configPage` disables the legacy `showConfiguration` / `webviewclosed` flow
entirely.** A page that navigates to `pebblejs://close#<json>` is silently discarded — and even
in the legacy flow, leaving the page with the **back button never fires `webviewclosed`**
(documented). That is exactly how the settings ended up "change, press back, nothing happens".

The page-side bridge is injected by the host, so write it as:

```js
Pebble.addEventListener('ready', (event) => {
  if (event.target !== 'pkjs') return;               // 'pkjs' or 'plugin'
  Pebble.sendMessage('pkjs', { type: 'getState' }).then(apply);
});
// on every control change - no save button, no close navigation
Pebble.sendMessage('pkjs', { type: 'set', config: current() });
```

and on the PKJS side:

```js
Pebble.addEventListener('configmessage', (e) => {
  switch ((e.data || {}).type) {
    case 'getState': e.respond(readConfig()); break;
    case 'set': /* persist + push */ e.respond(readConfig()); break;
    default: e.respond({ error: 'unknown message type' });
  }
});
```

**Every branch must call `e.respond`**, otherwise the page waits out `CONFIG_MESSAGE_TIMEOUT`
(30 s). The page shares the app's network permissions, so bundle everything it needs — no CDN.

### Verifying the settings page without a phone

pypkjs serves the bundled page itself and exposes a bridge WebSocket, so this whole loop is
testable in the emulator:

```bash
P=$(pgrep -f pypkjs | head -1)
PORT=$(tr '\0' '\n' < /proc/$P/cmdline | grep -A1 -- --port | tail -1)
curl -s "http://localhost:$PORT/config/<uuid>/" | grep -c __pebbleConfig   # page + shim served
```

Then drive the bridge as the page would — `ws://localhost:$PORT/config/<uuid>/bridge`,
messages `{id, method:'sendMessage', target:'pkjs', message:{...}}` in,
`{kind:'reply', id, json}` (double-decode `json`) out. `/tmp/config_bridge_check.py` does this.
Cross-check with `pebble screenshot` that the watch actually changed.

Other emulator controls worth remembering: `pebble emu-steps`, `emu-battery`,
`emu-set-location`, `emu-time-format`, `emu-set-time`, `emu-app-config`, `emu-permission`.

## Supported Platforms

`targetPlatforms` is **`gabbro` only**. A watchface receives **no button and no touch
events** on any platform, so there is no click handler here. gabbro is round, 64 colours,
128 KB app, 256 KB resources (currently ~11 KB, all fonts).

## Commands

```bash
pebble build                                   # normal build
ARC_PREVIEW=1 pebble build                     # bakes sample readings into the face
ARC_DARK=1 pebble build                        # starts in the dark palette, for screenshots
ARC_LIGHT=1 pebble build                       # pretends the backlight is lit (QEMU never lights)
ARC_CHARGE=1 pebble build                      # pretends the watch is on the dock
pebble install --emulator gabbro --vnc
pebble screenshot --emulator gabbro --vnc --scale 2 --no-open shot.png
pebble kill                                    # restart to re-read fixtures
pebble install --phone <phone-ip>           # real watch (dev connection on, ws port 9000)
```

## Image assets — formats and limits

Full write-up (with the weather code table, palette URLs and badge icon dimensions):
`/mnt/d/Users/famichu/OneDrive/hobby/Pebble/simple/pebble-research-assets-and-weather.md`.

PNG, ideally **palettised down to the platform's colour count** (gabbro is a 64-colour
platform). Reference material in `guides/app-resources/`:

| Media `type` | Notes |
| --- | --- |
| `bitmap` | current, recommended form. `"file": "images/x.png"` |
| `png` | legacy alias for `bitmap` with `storageFormat: png`; **discouraged** (unoptimised) |
| `font` | TTF (see below) |
| `vframe` | animated frames |

`bitmap` attributes:

- `memoryFormat`: `Smallest` (default) | `SmallestPalette` | `1Bit` | `8Bit` | `1BitPalette` |
  `2BitPalette` | `4BitPalette`
- `spaceOptimization`: `storage` (default except Aplite) or `memory`
- `storageFormat`: `pbi` or `png` — prefer `spaceOptimization` instead

An unsupported combination **fails the build** (e.g. a `1Bit` unpalettised PNG; palettised
1-bit is fine). In code: `gbitmap_create_with_resource(RESOURCE_ID_X)` + `BitmapLayer`, and
**`bitmap_layer_set_compositing_mode(layer, GCompOpSet)` is required for transparency** — same
for `graphics_context_set_compositing_mode(ctx, GCompOpSet)` with `graphics_draw_bitmap_in_rect`.
Official 64-colour palette files are downloadable (`.act` for Photoshop, `.pal` for GIMP,
`.ai` for Illustrator, `.aseprite` for Aseprite, in both raw and Sunlight-corrected variants).

## Weather condition codes — exactly 9

`weather/location`'s `condition_code` is documented as one of: `sun`, `partly_cloudy`, `cloudy`,
`light_rain`, `heavy_rain`, `light_snow`, `heavy_snow`, `rain_and_snow`, `unknown`. No
thunderstorm / fog / sleet / wind codes exist, so **9 icons** cover it. Two things worth knowing
before you draw them:

- The plugin can serve `condition_code` as **`longText`** rather than `shortText` — read both.
- `condition` and `condition_code` also offer **`icon`** (monochrome) and **`image`** (colour)
  shapes, but only if you ask: pass `iconPixelSize` to `subscribeToSource`. They arrive as
  4-bpp palettised base64 bitmaps. So a face can render the plugin's own artwork instead of
  bundling icons — which is what the official `weather-face` example does, and it is why that
  project ships no weather image assets at all. Bundling 9 own-artwork PNGs is the alternative
  if you want a consistent look regardless of provider.


If you need more information on the `pebble` command or a sub-command, append `--help`.

## Verify your work

After every change, build, install, look at the result and read the logs. Do not stop at a successful build.

```bash
pebble build
pebble install --emulator emery --logs   # streams APP_LOG output; Ctrl-C once the app is up
pebble screenshot --scale 6 --no-open screenshot.png   # then view screenshot.png
pebble emu-button click select                          # drive the app
pebble screenshot --scale 6 --no-open screenshot.png   # check the new state
```

`pebble logs --emulator emery` streams until Ctrl-C, so run it in a second terminal or in the background while you interact with the app, and stop it before moving on.

Only keep a connection open (`pebble logs`, `--logs`) while you actually need its output. On a physical watch (`--phone` / `--cloudpebble`), an open log stream keeps Bluetooth active and drains the battery of the watch and phone. Leave out `--logs` when you only need to install, and stop any log stream as soon as you have what you need.

Repeat with `--emulator <platform>` for each platform in `targetPlatforms` in package.json. Round displays (chalk, gabbro) and the smaller aplite/diorite screens need their own check.

### Headless Environments

If you're running in an environment without a window server (e.g., headless Linux, Docker, CI), you must add `--vnc` to **all commands that interact with the emulator**. This includes app installs, screenshots, button presses, and any `emu-*` commands:

```bash
pebble install --emulator basalt --vnc
pebble screenshot --vnc --scale 6 --no-open screenshot.png
pebble emu-button --emulator basalt --vnc click select
```

The `--vnc` flag enables a VNC-based display backend that doesn't require X11.

## Project Structure

```
src/c/           - C source files for the watchapp
src/pkjs/        - PebbleKitJS files (currently empty)
worker_src/c/    - Worker source files (optional, not present)
resources/       - Images, fonts, and other resources (not present)
```
## Configuration

By default, this project is initialized as a watchface. To make it an app, replace "watchface": true with "watchface": false in package.json.

## Architecture

The application follows the standard Pebble app architecture:

1. **Main Entry Point**: `src/c` - The `main()` function initializes the app and starts the event loop
2. **Window Management**: Single window app with text layer for displaying button press feedback
3. **Event Handling**: Button click handlers registered via `prv_click_config_provider` for UP, DOWN, and SELECT buttons

## SDK Documentation

The full Pebble SDK documentation is available at https://developer.repebble.com.

An index of every page is at https://developer.repebble.com/llms.txt. Use it to discover what's available. Every page also has a Markdown version: append `.md` to any documentation URL to fetch plain Markdown instead of HTML (e.g. `https://developer.repebble.com/guides/events-and-services/buttons.md`). Prefer the `.md` form when reading docs.

Main Categories:
- Tutorials - Step-by-step learning (C watchface tutorial in 5 parts, advanced topics)
- Developer Guides - Comprehensive reference organized by topic

Key Sections:
- App Resources - Images, fonts, vector graphics, 256 resource limit
- User Interfaces - Layer hierarchy, TextLayer, MenuLayer, round vs rectangular displays
- Events & Services - Buttons, accelerometer, compass, health data, background workers
- Communication - Bluetooth AppMessage, PebbleKit JS/Android/iOS integration
- Graphics & Animations - Drawing APIs, property animations, vector graphics
- Debugging - App logs, GDB, common errors and solutions
- Best Practices - Multi-platform support, battery conservation, modular architecture
- Design & Interaction - Glance-first design, one-click actions, platform guidelines
- App Store Publishing - Submission requirements, assets, analytics

Key Entry Points:
- https://developer.repebble.com/tutorials/watchface-tutorial/part1 - C development start
- https://developer.repebble.com/guides/events-and-services/buttons - Button handling
- https://developer.repebble.com/guides/user-interfaces/layers - UI foundations

## Development Best Practices

- Whenever making changes, run `pebble screenshot --scale 6 --no-open screenshot.png` and view the screenshot to make sure it's what the user requested. If not, make more changes until it does what it's supposed to.

## Emulator Button Control

Control emulator buttons programmatically with `pebble emu-button`:

```bash
# Click a button (press and release)
pebble emu-button click select

# Long press (e.g., 2 seconds to exit app)
pebble emu-button click back --duration 2000

# Repeat clicks (e.g., scroll down 5 times)
pebble emu-button click down --repeat 5

# Faster repeat interval
pebble emu-button click up --repeat 3 --interval 100
```

**Actions:**
- `click` - Press then release (use `--duration` for long press)
- `push` - Hold button down (use `release` to let go)
- `release` - Release all buttons

**Buttons:** `back`, `up`, `select`, `down`

**Best Practices:**
- Use `click` for normal navigation and selection
- Use `click --duration 2000` for long press (e.g., back button to exit)
- Use `--repeat` to scroll through menus instead of multiple commands
- After making UI changes, take a screenshot to verify the result

## AI Interaction Guidelines

- When given an image of a watchface to replicate, describe the target watchface in precise detail. Note every visual element present, as well as size, alignment, font weight, spacing, and location.

## AI Code Review Guidelines

- Once you think you've fulfilled the user's request, ask yourself if you see any issues with the current screenshot, and if there are any differences between the screenshot and the reference image or the user's description. If so, fix them.

## Traps hit while building this face

Each of these compiled or built cleanly and only showed up in a screenshot or an error log:

- **Layers do not erase.** A per-second hand on its own layer smeared into a fan, and a
  `GColorClear` TextLayer ghosted the previous date string. `prv_face_draw` therefore owns the
  root layer and starts by filling the whole bounds white; there are no TextLayers at all.
- **`MESSAGE_KEY_*` are `extern uint32_t`, not constants** — a `switch` on them fails with
  "case label does not reduce to an integer constant". Use an if-chain.
- **Several `sendAppMessage` calls in one tick drop the last one.** Sending battery, temps,
  unit and `weather_code` as four messages lost `weather_code`, so the icon never changed.
  Send one message per envelope.
- `GRect` is `{ GPoint origin; GSize size; }` — no `.x`, `.y`, `.w`, `.h`, `.max`.
- The array macro is `ARRAY_LENGTH`; `ARRAY_SIZE` does not exist.
- gabbro has no `FONT_KEY_LINE_EXTRA_LARGE`; `TextLayer` defaults to an opaque white
  background; `Tuple` strings are `tuple->value->cstring`.
- **`characterRegex` filtered the kanji out of the date font** and they silently fell back to
  nothing. The TTFs are pre-subsetted with fontTools, so the regex was dropped from
  `package.json` and `(土)` renders.
- Pale colours vanish on the white face: `GColorRajah` sun and `GColorLightGray` cloud read as
  blank. `GColorSunsetOrange` and `GColorDarkGray` are visible.
- The toolchain emits `has a LOAD segment with RWX permissions` and
  `package.json declares no usesPermissions` on every build. Both are expected here.
- **An inverted enum range check compiles silently.** `mode <= HAND_30S && mode >= HAND_5S` is
  always false (the enum runs NONE=0 … SECOND=5), so the sub-minute timers never armed and the
  hand froze. Write ranges low→high, and **verify cadence behaviourally** rather than by reading
  the code: burst-screenshot and compare the hand angle plus the detected pixel count — identical
  counts across samples mean no redraw happened at all.
- **Compacting the slots list and then indexing `s_slots[i]` by draw position** shows an empty
  circle whenever a leading slot is `SLOT_NONE`. Collect the non-none assignments into their own
  array and index that.
- `(count - 1) / 2` is integer division: for 2 badges it yields 0, so both landed on the same
  angle and the circles overlapped. Use explicit angle tables per count.
- `AppTimer` handles are invalid once their callback has run — clear the handle inside the
  callback before re-arming, or a later `app_timer_cancel()` touches freed memory.
- **QEMU never lights its backlight but still renders screenshots at full brightness.** In the
  emulator `light_is_on()` stays false while the face background measures 255, so `emu-accel` /
  `emu-button` cannot exercise the lit branch of "backlight only". `ARC_LIGHT=1 pebble build`
  forces `s_backlight_on` for that check alone. **Confirmed working on real hardware** (2026-12-20,
  reported from the watch): the hand appears only while the backlight is lit.

## Fonts

`resources/fonts/*.ttf` are subsets of Noto Sans JP (OFL) instanced from
`NotoSansJP-VF.ttf` at `wght=300` with fontTools; the pixel height comes from the resource
name's trailing number (`FONT_TIME_74` → 74), or an explicit `pixelHeight`.

```bash
~/pebble/tools/.venv/bin/python -m fontTools.varLib.instancer NotoSansJP-VF.ttf wght=300 -o light.ttf
~/pebble/tools/.venv/bin/python -m fontTools.subset light.ttf --text="0123456789:" \
  --layout-features='' --no-hinting --desubroutinize -o time.ttf
```

## Thumbnail (menu icon)

The image the Pebble app shows in its watchface list comes from the media entry flagged
`"menuIcon": true` — there is no separate preview field in `appinfo.json` or the resource schema.

- **Hard limit 25×25**: `process_sdk_resources.py` sets `max_menu_icon_dimensions=(25, 25)` and
  `bld.fatal()`s above it. A 260×260 screenshot must be reduced.
- **Exactly one** flagged entry, or `generate_appinfo.py` raises. With none, `.icon_resource_id`
  becomes `DEFAULT_MENU_ICON` — that is the placeholder the list showed before.
- `dev/make_thumbnail.py [source.png]` regenerates `resources/images/menu_icon.png`: downscale,
  circular mask, then 25×25.
- Verify by reading `build/gabbro/appinfo.auto.c` for `.icon_resource_id = RESOURCE_ID_MENU_ICON`;
  the pixels live in `gabbro/app_resources.pbpack`, not as a loose file in the pbw.

## Bitmap icons (from `icon/`)

The 10 supplied PNGs in `/mnt/d/Users/famichu/OneDrive/hobby/Pebble/simple/icon/` (9 weather
codes + `steps.png`) replace the vector shoe and weather art. `dev/make_icons.py` turns them
into 20 resources:

```bash
~/pebble/tools/.venv/bin/python dev/make_icons.py     # -> resources/images/{light,dark}/
```

- Source art is ~2442x1600 RGBA. It is **fitted whole-canvas into 40x26**, never cropped: the
  rain and snow artwork intentionally reaches the frame edge, so cropping to the alpha bbox
  would make those icons bigger than `sun`.
- **The artwork is white line art on transparency** (53-74% pure `#ffffff`, `sun` being yellow).
  White on the light face is invisible, so the `light` variant remaps opaque pixels with
  luminance >= 200 to black and leaves saturated colours alone — the yellow sun survives in both.
  `cloudy` measures mean luminance 0 (light) vs 254 (dark); `sun` is 194 in both.
- Declared as `{"type": "bitmap", "memoryFormat": "8Bit", "spaceOptimization": "storage"}`.
  `GBitmapFormat8Bit` is **6-bit colour + a 2-bit alpha**, i.e. exactly gabbro's 64-colour model.
  The SDK compiles RGBA PNGs of this kind without complaint; the whole set costs **+5 KB**
  (16.3 KB / 256 KB).
- Names are `ICON_<CODE>_LIGHT` / `ICON_<CODE>_DARK`. Note the file is `partly_cloud.png` while
  the resource is `ICON_PARTLY_CLOUDY_*`.
- **Transparency needs `GCompOpSet`**: `prv_draw_icon` sets it before
  `graphics_draw_bitmap_in_rect` and restores `GCompOpAssign` afterwards, or the transparent
  field paints as an opaque box and the text loses its overwrite.
- `prv_load_icons()` swaps the whole variant set when the palette flips, so changing the theme
  (including solar) changes the icons too. Loaded in `window_load`, destroyed in `window_unload`.
- **There is no battery icon in `icon/`** — the phone-battery badge and the watch-battery glyph
  above the time are still vector. Add `battery.png` and re-run the script to switch them.

### Verifying icon rendering

`pebble send-app-message --emulator gabbro --vnc --int <key>=<value>` takes **numeric message
keys**, not names — read them from `build/src/message_keys.auto.c` (`weather_code` was 10004,
`theme_mode` 10006). Injected values get overwritten by pypkjs re-pushing its own `values`, so
prefer the real path for settings: send `{type:'set', config:{...}}` over
`ws://localhost:<port>/config/<uuid>/bridge`. Screenshot-to-screenshot comparisons must allow a
few seconds of settle; a hash match between two different codes was that clobbering, not a bug.

