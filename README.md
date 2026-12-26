# Arc — Pebble Round 2 watchface

A gabbro (Pebble Round 2, 260×260 round, 64 colours) watchface built with the rePebble
SDK 4.44 / pebble-tool 5.5.0. Version **1.00**.

![light](docs/light.png)

`docs/social-preview.png` (1280×640) is the repository's social preview artwork — GitHub has no
API for it, so it is uploaded from Settings → General → Social preview.

## What it shows

| Element | Detail |
| --- | --- |
| Time | `HH:MM`, large thin digits (bundled Noto Sans JP Light subset at 74 px) |
| Date | `2026/12/18(金)` or `12/18/2026 (Fri)`; the year can be hidden |
| Second hand | a short grey bar riding the bezel, 1/5/10/15/30 s or off |
| Watch battery | always shown above the time |
| Status badges | 0–3 slots, each set to steps, phone battery or weather |

## Where the data comes from

Nothing here needs a plugin of your own.

| Reading | Source |
| --- | --- |
| Steps | the watch — `health_service_sum_today(HealthMetricStepCount)` |
| Watch battery | the watch — `battery_state_service_peek()` |
| Phone battery | built-in `phone/phone_state` → `battery_level` (iOS reports in 5% steps) |
| Weather | built-in `weather/location` → `low`, `high`, `condition_code`, `sunrise`, `sunset` |

PebbleKit JS subscribes to the two built-in plugins and pushes one AppMessage per envelope.
Sending several messages within the same tick drops the last one, so batching is deliberate.

## Thumbnail

`resources/images/menu_icon.png` is registered with `"menuIcon": true`, which is what the Pebble
app shows for the face in its watchface list. Two constraints are enforced by the SDK build:

- **Maximum 25×25** — `process_sdk_resources.py` sets `max_menu_icon_dimensions=(25, 25)` and
  calls `bld.fatal()` for anything larger, so the 260×260 screenshot cannot be used directly.
- **Exactly one** entry may carry `menuIcon`; two raises `More than one resource is set to be your
  menuIcon!`. With none at all the header falls back to `DEFAULT_MENU_ICON`, which is why the list
  showed a placeholder.

`dev/make_thumbnail.py` regenerates it: the face screenshot is downscaled, masked to a circle (so
a round platform still reads round) and reduced to 25×25.

```sh
python dev/make_thumbnail.py docs/light.png
```

The result lands in the firmware header, not in `appinfo.json` — `build/gabbro/appinfo.auto.c`
carries `.icon_resource_id = RESOURCE_ID_MENU_ICON`, and the pixels go into
`gabbro/app_resources.pbpack`.

## Settings

`package.json` declares `configPage`, so the mobile app renders `src/pkjs/config.html` and talks
to `src/pkjs/index.js` over the config-message channel (`Pebble.sendMessage` / `configmessage`).
Note that declaring `configPage` **disables** the legacy `showConfiguration` / `webviewclosed`
flow — a `pebblejs://close#` redirect would be silently discarded.

Changes apply live, and are mirrored into the watch's own persist flash so a cold start draws the
right theme before PebbleKit JS has booted:

- **Date layout** — Japanese or US, both with slashes
- **Hide the year**
- **Theme** — light, dark, solar (dark between sunset and sunrise; the watch evaluates this itself
  from the timestamps, so it keeps working between refreshes), or **split**
- **Second hand** — off / 30 / 15 / 10 / 5 s / every second
- **Second hand only while the backlight is on** — also stops waking the watch for it in the dark
- **Status slots** — left / centre / right, each none, steps, phone battery or weather
- **Temperature unit** — follow the phone, or force °C / °F (converted phone-side from Celsius)

### Split theme

`split` uses the hour hand as the boundary: the half clockwise-ahead of it is light and the rest is
dark, so at 06:00 the left side is light, at 12:00 the right, at 03:00 below and at 09:00 above,
with the line swinging half a degree each minute.

The face is drawn entirely with the light palette and `prv_remap_dark_half()` then inverts the dark
half in the captured frame buffer (gabbro stores one `GColor8` per pixel, and the two themes differ
in only four palette indices). That is what lets a glyph straddling the line come out half one
theme and half the other — the SDK has no clipping rectangle, so masking a glyph per side is not
possible. Anything outside those four indices, notably the yellow charging bolt, is untouched.

## Power notes

`TimeUnits` has no sub-minute granularity, so the 5/10/15/30 s options are driven by
`app_timer_register()` re-armed on wall-clock boundaries rather than `SECOND_UNIT` with skipped
draws — skipping would not reduce wakeups. Every second is the only mode on `SECOND_UNIT`, and
even that falls back to `MINUTE_UNIT` while the backlight is off if you enable that option.

## Building

```sh
pebble build
pebble install --emulator gabbro --vnc
pebble screenshot --emulator gabbro --vnc --scale 2 --no-open shot.png
pebble install --phone <phone-ip>          # dev connection on; WebSocket port 9000
```

`--vnc` is required for every emulator command on a headless machine.

Optional build flags (development only — never ship these):

```sh
ARC_PREVIEW=1 pebble build   # sample readings baked into the badges
ARC_DARK=1 pebble build      # start in the dark palette
ARC_LIGHT=1 pebble build     # pretend the backlight is lit (QEMU never lights it)
```

### Regenerating the fonts

`resources/fonts/*.ttf` are subsets of Noto Sans JP (SIL OFL 1.00), instanced from the variable
font at `wght=300`. The pixel height comes from the resource name's trailing number.

```sh
python -m fontTools.varLib.instancer NotoSansJP-VF.ttf wght=300 -o light.ttf
python -m fontTools.subset light.ttf --text="0123456789:" \
  --layout-features='' --no-hinting --desubroutinize -o resources/fonts/time.ttf
```

### Regenerating the icons

`dev/make_icons.py` reads the source artwork and writes `resources/images/{light,dark}/`. Pass
the source directory as the first argument:

```sh
python dev/make_icons.py /path/to/icon
```

The sources are white line art on transparency, so the `light` set remaps near-white pixels to
black and leaves saturated colours (the yellow sun) alone. Artwork is fitted whole-canvas rather
than cropped to the alpha bbox, because the rain and snow designs intentionally reach the frame.

## Layout

```
src/c/arc-face.c        watchface; one root-layer update proc paints everything
src/pkjs/index.js       phone-side: plugin subscriptions, settings, AppMessage batching
src/pkjs/config.html    bundled settings page
resources/fonts/        Noto Sans JP subsets (time 74 px, date 24 px, badge 14 px)
resources/images/       icon variants, generated by dev/make_icons.py
dev/                    fixture data and verification helpers (not shipped)
```

Budget: ~16 KB of resources against 256 KB, ~5 KB of RAM against 128 KB.

## Known limits

- Plugin sources and actions run on the phone, so the emulator only has the fixture data pypkjs
  ships; `dev/fixtures.json` overrides it via `PYPKJS_PLUGIN_FIXTURES`.
- QEMU never lights its backlight yet still renders screenshots at full brightness, so the lit
  branch of the backlight option can only be checked with `ARC_LIGHT=1`.
- A watchface receives no button or touch events on any platform, so there is no in-face
  navigation — everything is configured from the phone.

## Licence

Source and artwork are under the **MIT Licence** — see [LICENSE](LICENSE). That covers `src/`,
`wscript`, `dev/`, `docs/` and `store/`.

`resources/fonts/time.ttf` and `resources/fonts/date.ttf` are **not** MIT. They are subsets of
Noto Sans JP, licensed under the **SIL Open Font License, Version 1.1** (verified from the files'
own `nameID 13`), whose full text ships in `resources/fonts/OFL.txt`. OFL condition 4 forbids
distributing the font software under any other licence, so the MIT grant is to be read as
excluding them.

Attribution, carried in the font `name` table as well:

```
Copyright (c) 2014-2021 Adobe (http://www.adobe.com/), with Reserved Font Name 'Source'.
```

The reserved name is `Source` only, so these Modified Versions keeping the `Noto Sans JP` family
name are compliant. The status icons in `resources/images/` are original artwork generated for
this project, under the same MIT terms as the source.

## Store submission

`dev/make_store_assets.py` builds `store/` from the two theme screenshots: the face is split along
a 45-degree anti-diagonal (light upper-left, dark lower-right) and masked to a circle, then sized.

| File | Size | Use |
| --- | --- | --- |
| `store/icon_small.png` | 80×80 | `--icon-small` (the appstore thumbnail) |
| `store/icon_large.png` | 144×144 | `--icon-large` |
| `store/gabbro_split.png` | 260×260 | `--screenshots` gallery, both themes in one |
| `store/gabbro_light.png` / `gabbro_dark.png` | 260×260 | optional extra gallery shots |

`pebble publish` infers the platform from the filename prefix, so keep the `gabbro_` names. These
are **separate from `menuIcon`**, which only drives the on-watch launcher and Watchfaces list.

`docs/split.png` is a real capture of the split theme instead of a composite. It was shot at
19:30:00, where the hour hand puts the boundary exactly on the 45-degree anti-diagonal (light
upper-left, dark lower-right) and the second hand points at twelve, so it can stand in for
`store/gabbro_split.png` without any assembly.

```sh
python dev/make_store_assets.py
```
