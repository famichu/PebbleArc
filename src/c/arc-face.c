#include <pebble.h>
#include <message_keys.auto.h>

// Arc — Pebble Round 2 (`gabbro`, 260x260 round, 64 colours).
//
// Geometry comes from measuring the reference artwork (image.png is exactly 260x260) and then
// re-measuring emulator screenshots: FONT_TIME_74 paints its ink ~20px below the layer's top,
// so the time box sits at y=34 to land the digits at y~54..111, and the date box at y=116 to
// land y~119..144.
//
// Everything is painted by one update proc on the window's root layer, starting with an opaque
// background fill. Layers do not erase themselves: a per-second hand on a separate layer smears
// into a fan, and a GColorClear TextLayer ghosts its previous string.
//
// Power: the official guide states each tick is a CPU wakeup and that fewer ticks means more
// asleep time (guides/battery-life). TimeUnits has no sub-minute granularity, so the 5/10/15/30s
// options are driven by app_timer_register() re-armed on wall-clock boundaries rather than by
// SECOND_UNIT with skipped frames - skipping would still wake the watch every second.

#define FACE_WIDTH 260
#define FACE_CENTRE_X 130
#define FACE_CENTRE_Y 130

// r=117 clears every element: the time digits reach r~111 at their corners and the badge
// circles reach r~113 at their outermost point, so the bar only ever touches the bezel.
#define HAND_INNER_RADIUS 117
#define HAND_OUTER_RADIUS 129
#define HAND_HALF_WIDTH 3

#define BADGE_RADIUS 32
#define BADGE_COUNT 3
#define BADGE_ARC_RADIUS 80

// Watch battery row, above the time. The hand at 12 o'clock occupies y 1..13, so y=26 is clear.
#define WB_Y 26
#define WB_TEXT_W 40
#define WB_ICON_W 18

enum {
  WEATHER_SUN = 0,
  WEATHER_PARTLY_CLOUDY,
  WEATHER_CLOUDY,
  WEATHER_LIGHT_RAIN,
  WEATHER_HEAVY_RAIN,
  WEATHER_LIGHT_SNOW,
  WEATHER_HEAVY_SNOW,
  WEATHER_RAIN_AND_SNOW,
  WEATHER_UNKNOWN,
};

enum { THEME_LIGHT = 0, THEME_DARK, THEME_SOLAR, THEME_SPLIT };

enum { HAND_NONE = 0, HAND_30S, HAND_15S, HAND_10S, HAND_5S, HAND_SECOND };

enum { SLOT_NONE = 0, SLOT_STEPS, SLOT_PHONE_BATTERY, SLOT_WEATHER };

// Index by HAND_*; 0 means "no sub-minute timer". HAND_SECOND uses the tick timer instead.
static const uint32_t s_hand_interval_s[6] = { 0, 30, 15, 10, 5, 1 };

typedef struct {
  GColor background;
  GColor ink;
  GColor hand;
  GColor badge;
  GColor muted;
} Palette;

// Rajah and LightGray vanish against white, so the light palette leans on saturated tones.
static const Palette s_palette_light = {
  GColorWhite, GColorBlack, GColorDarkGray, GColorDarkGray, GColorDarkGray,
};
static const Palette s_palette_dark = {
  GColorBlack, GColorWhite, GColorLightGray, GColorLightGray, GColorLightGray,
};

enum {
  IC_STEPS = 0, IC_SUN, IC_PARTLY_CLOUDY, IC_CLOUDY, IC_LIGHT_RAIN, IC_HEAVY_RAIN,
  IC_LIGHT_SNOW, IC_HEAVY_SNOW, IC_RAIN_AND_SNOW, IC_UNKNOWN, IC_COUNT,
};

// The supplied artwork is white line art on transparency: perfect on the dark palette, invisible
// on white. dev/make_icons.py derives a black-ink variant for light mode and keeps saturated
// colours (the yellow sun) in both.
static const uint32_t s_res_light[IC_COUNT] = {
  RESOURCE_ID_ICON_STEPS_LIGHT, RESOURCE_ID_ICON_SUN_LIGHT, RESOURCE_ID_ICON_PARTLY_CLOUDY_LIGHT,
  RESOURCE_ID_ICON_CLOUDY_LIGHT, RESOURCE_ID_ICON_LIGHT_RAIN_LIGHT, RESOURCE_ID_ICON_HEAVY_RAIN_LIGHT,
  RESOURCE_ID_ICON_LIGHT_SNOW_LIGHT, RESOURCE_ID_ICON_HEAVY_SNOW_LIGHT,
  RESOURCE_ID_ICON_RAIN_AND_SNOW_LIGHT, RESOURCE_ID_ICON_UNKNOWN_LIGHT,
};
static const uint32_t s_res_dark[IC_COUNT] = {
  RESOURCE_ID_ICON_STEPS_DARK, RESOURCE_ID_ICON_SUN_DARK, RESOURCE_ID_ICON_PARTLY_CLOUDY_DARK,
  RESOURCE_ID_ICON_CLOUDY_DARK, RESOURCE_ID_ICON_LIGHT_RAIN_DARK, RESOURCE_ID_ICON_HEAVY_RAIN_DARK,
  RESOURCE_ID_ICON_LIGHT_SNOW_DARK, RESOURCE_ID_ICON_HEAVY_SNOW_DARK,
  RESOURCE_ID_ICON_RAIN_AND_SNOW_DARK, RESOURCE_ID_ICON_UNKNOWN_DARK,
};
// Index by WEATHER_*; the enum order matches this table.
static const int8_t s_weather_icon[9] = {
  IC_SUN, IC_PARTLY_CLOUDY, IC_CLOUDY, IC_LIGHT_RAIN, IC_HEAVY_RAIN,
  IC_LIGHT_SNOW, IC_HEAVY_SNOW, IC_RAIN_AND_SNOW, IC_UNKNOWN,
};

// Both ink variants are always resident: the split theme needs light and dark artwork on
// screen at the same time, and 10 icons cost about 10 KB against a 128 KB budget.
static GBitmap *s_icons[2][IC_COUNT];   // [0] light artwork, [1] dark artwork
static GBitmap *s_charging_icon;   // one fixed ChromeYellow asset, shared by both themes

// Hour-hand direction, cached per frame for the split theme: sin/cos of the angle measured
// clockwise from 12, over TRIG_MAX_RATIO.
static int32_t s_split_angle;
static int32_t s_split_sin;
static int32_t s_split_cos;

static Window *s_window;
static Layer *s_root_layer;

static GFont s_time_font;
static GFont s_date_font;
static GFont s_badge_font;

static char s_steps_text[12] = "--";
static char s_battery_text[8] = "--";
static char s_weather_text[14] = "--";
static char s_watch_battery_text[8] = "--";
static int32_t s_battery_level = -1;
static int32_t s_temp_low = 0;
static int32_t s_temp_high = 0;
static bool s_weather_seen = false;
static char s_temp_unit[4] = "°C";
static uint8_t s_weather_code = WEATHER_UNKNOWN;

static bool s_date_us = false;
static bool s_hide_year = false;
static int32_t s_theme_mode = THEME_LIGHT;
static int32_t s_hand_mode = HAND_SECOND;
static bool s_hand_backlight_only = true;
static bool s_backlight_on = false;
static int32_t s_slots[BADGE_COUNT] = { SLOT_STEPS, SLOT_PHONE_BATTERY, SLOT_WEATHER };
static int32_t s_sunrise = 0;
static int32_t s_sunset = 0;
static bool s_has_sun_times = false;

static const Palette *s_pal = &s_palette_light;

static char s_time_buffer[8];
static char s_date_buffer[24];

static AppTimer *s_hand_timer;

static const char *const s_weekday_jp[7] = {
  "日", "月", "火", "水", "木", "金", "土",
};
static const char *const s_weekday_en[7] = {
  "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat",
};

static void prv_schedule_hand(void);
static void prv_apply_tick_units(void);
static void prv_tick_handler(struct tm *tick_time, TimeUnits units_changed);
static void prv_apply_theme(void);

// Settings live on the phone too, but the phone only pushes them once PebbleKit JS has booted,
// which is hundreds of milliseconds after the first frame. Without a local copy every cold start
// drew one flash of the default light palette before the real theme arrived, so the choices are
// mirrored into app flash here and loaded before anything is drawn.
#define SETTINGS_KEY 1
#define SETTINGS_VERSION 1

typedef struct {
  uint32_t version;
  int32_t date_us;
  int32_t hide_year;
  int32_t theme_mode;
  int32_t hand_mode;
  int32_t hand_backlight_only;
  int32_t slots[BADGE_COUNT];
  int32_t sunrise;
  int32_t sunset;
} Settings;

static void prv_load_settings(void) {
  Settings s;
  int32_t read = persist_read_data(SETTINGS_KEY, &s, sizeof(s));
  if (read != (int32_t)sizeof(s) || s.version != SETTINGS_VERSION) {
    return;   // nothing stored yet, or written by an incompatible build: keep the defaults
  }
  s_date_us = s.date_us != 0;
  s_hide_year = s.hide_year != 0;
  s_theme_mode = s.theme_mode;
  s_hand_mode = (s.hand_mode >= HAND_NONE && s.hand_mode <= HAND_SECOND) ? s.hand_mode : HAND_SECOND;
  s_hand_backlight_only = s.hand_backlight_only != 0;
  for (int i = 0; i < BADGE_COUNT; ++i) {
    s_slots[i] = (s.slots[i] >= SLOT_NONE && s.slots[i] <= SLOT_WEATHER) ? s.slots[i] : SLOT_NONE;
  }
  s_sunrise = s.sunrise;
  s_sunset = s.sunset;
  s_has_sun_times = s.sunrise > 0 && s.sunset > 0;
}

static void prv_save_settings(void) {
  Settings s = {
    .version = SETTINGS_VERSION,
    .date_us = s_date_us ? 1 : 0,
    .hide_year = s_hide_year ? 1 : 0,
    .theme_mode = s_theme_mode,
    .hand_mode = s_hand_mode,
    .hand_backlight_only = s_hand_backlight_only ? 1 : 0,
    .sunrise = s_sunrise,
    .sunset = s_sunset,
  };
  for (int i = 0; i < BADGE_COUNT; ++i) {
    s.slots[i] = s_slots[i];
  }
  persist_write_data(SETTINGS_KEY, &s, sizeof(s));
}

// With "backlight only" on, the hand is a light-up-only affordance: it is hidden while the
// screen is dark, and nothing is scheduled or woken for it either.
static bool prv_hand_should_draw(void) {
  if (s_hand_mode == HAND_NONE) {
    return false;
  }
  return !s_hand_backlight_only || s_backlight_on;
}

// ---------------------------------------------------------------- icons

static void prv_unload_icons(void) {
  for (int v = 0; v < 2; ++v) {
    for (int i = 0; i < IC_COUNT; ++i) {
      if (s_icons[v][i]) {
        gbitmap_destroy(s_icons[v][i]);
        s_icons[v][i] = NULL;
      }
    }
  }
  if (s_charging_icon) {
    gbitmap_destroy(s_charging_icon);
    s_charging_icon = NULL;
  }
}

// Both variants load once and stay resident, so any element can pick its own ink at draw time.
static void prv_load_icons(void) {
  if (!s_icons[0][0]) {
    for (int i = 0; i < IC_COUNT; ++i) {
      s_icons[0][i] = gbitmap_create_with_resource(s_res_light[i]);
    }
  }
  if (!s_icons[1][0]) {
    for (int i = 0; i < IC_COUNT; ++i) {
      s_icons[1][i] = gbitmap_create_with_resource(s_res_dark[i]);
    }
  }
  if (!s_charging_icon) {
    s_charging_icon = gbitmap_create_with_resource(RESOURCE_ID_ICON_CHARGING);
  }
}

// ---------------------------------------------------------------- split theme

// Light is the side where sin(phi - theta) > 0, theta being the hour-hand angle measured
// clockwise from 12. Written as a cross product that is sin(theta)*py + cos(theta)*px.
// Checked at 6:00 (theta=180, sin=0, cos=-1) where it reduces to -px: a point on the left has
// px<0 so the cross product is positive, i.e. left is light - the reference behaviour.
static bool prv_is_dark_side(int16_t x, int16_t y) {
  if (s_theme_mode != THEME_SPLIT) {
    return s_pal == &s_palette_dark;
  }
  int32_t px = x - FACE_CENTRE_X;
  int32_t py = y - FACE_CENTRE_Y;
  return (s_split_sin * py + s_split_cos * px) <= 0;
}

// In split mode the whole face is painted with the light palette and the dark half is inverted
// afterwards by prv_remap_dark_half(), so nothing here may pre-select dark artwork - that would
// invert twice.
static const Palette *prv_pal_at(int16_t x, int16_t y) {
  if (s_theme_mode == THEME_SPLIT) {
    return &s_palette_light;
  }
  return prv_is_dark_side(x, y) ? &s_palette_dark : &s_palette_light;
}

static void prv_update_split(void) {
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  int32_t minutes = (t->tm_hour % 12) * 60 + t->tm_min;   // 30 deg/hour, 0.5 deg/minute
  s_split_angle = (minutes * TRIG_MAX_ANGLE) / 720;
  s_split_sin = sin_lookup(s_split_angle);
  s_split_cos = cos_lookup(s_split_angle);
}

// gabbro's frame buffer holds one GColor8 per pixel: bits 7:6 alpha, bits 5:0 the palette index.
// The two palettes differ in exactly four indices - white/black swap for the background and ink,
// dark grey/light grey swap for the muted and badge tones - so flipping those on the dark half
// turns a light-painted face into the dark theme without touching anything else. The charging bolt
// keeps its yellow because it is not one of these indices.
static uint8_t prv_invert_pixel(uint8_t v) {
  const uint8_t alpha = v & 0xC0;
  switch (v & 0x3F) {
    case 0x3F: return (uint8_t)(alpha | 0x00);
    case 0x00: return (uint8_t)(alpha | 0x3F);
    case 0x15: return (uint8_t)(alpha | 0x2A);
    case 0x2A: return (uint8_t)(alpha | 0x15);
    default: return v;
  }
}

// There is no clipping rectangle in this SDK, so the dark half is produced by post-processing the
// captured frame buffer rather than by masking the draw. The half-plane is a straight line through
// the centre, so one division per row gives the boundary column and the pass stays contiguous.
static void prv_remap_dark_half(GContext *ctx) {
  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  if (!fb) {
    return;
  }

  const GRect bounds = gbitmap_get_bounds(fb);
  const int32_t s = s_split_sin;
  const int32_t c = s_split_cos;

  for (int16_t y = bounds.origin.y; y < bounds.origin.y + bounds.size.h; ++y) {
    GBitmapDataRowInfo info = gbitmap_get_data_row_info(fb, y);
    int16_t first = info.min_x;
    int16_t last = info.max_x;
    if (last < first) {
      continue;   // row lies outside the round panel
    }

    if (c == 0) {
      if (s * (y - FACE_CENTRE_Y) > 0) {
        continue;   // the whole row is on the light side
      }
    } else {
      const int32_t edge = FACE_CENTRE_X - (s * (y - FACE_CENTRE_Y)) / c;
      if (c > 0) {
        last = (edge < last) ? (int16_t)edge : last;
      } else {
        first = (edge > first) ? (int16_t)edge : first;
      }
      if (last < first) {
        continue;
      }
    }

    for (int16_t x = first; x <= last; ++x) {
      info.data[x] = prv_invert_pixel(info.data[x]);
    }
  }

  graphics_release_frame_buffer(ctx, fb);
}

// ---------------------------------------------------------------- text layout

enum { ADV_TIME, ADV_DATE, ADV_BADGE };

// Per-character draw boxes get this much extra width purely to keep the renderer's overflow test
// from firing; layout still advances by the measured width.
#define TEXT_BOX_SLACK 40

static int16_t prv_utf8_len(uint8_t c) {
  if (c < 0xC0) return 1;
  if (c < 0xE0) return 2;
  if (c < 0xF0) return 3;
  return 4;
}

// Advances measured from the shipped TTFs (fontTools, advance_width * em / units_per_em) and
// rounded up. Digits are tabular in both fonts. time.ttf em 74: digit 39.6, ':' 18.5. date.ttf
// em 24: digit 12.8, '/' 9.5, '-' 8, '(' ')' 7.6, CJK 24 (full width), '%' 21.5, '~' 12.8,
// 'C' 15, '°' 8.4. The badge font is date.ttf at em 14, scaled by the same table.
static int16_t prv_date24_adv(uint8_t c, int16_t n) {
  if (n >= 3) return 24;
  if (n == 2) return 9;
  if (c >= '0' && c <= '9') return 13;
  switch (c) {
    case '/': return 10;
    case '-': return 8;
    case '(': return 8;
    case ')': return 8;
    case '%': return 22;
    case '~': return 13;
    case 'C': return 16;
    default: return 13;
  }
}

static int16_t prv_adv(int kind, const uint8_t *s, int16_t n) {
  if (kind == ADV_TIME) {
    return (s[0] == ':') ? 19 : 40;
  }
  int16_t base = prv_date24_adv(s[0], n);
  return (kind == ADV_BADGE) ? (int16_t)((base * 14 + 12) / 24) : base;
}

// Draws a string centred inside [box_x, box_x + box_w] one character at a time, taking the
// palette of whichever side each glyph lands on. This SDK has no clipping API and no text
// measurement, so per-character placement against a precomputed advance table is the only way
// to split a string across the two halves.
static void prv_draw_text(GContext *ctx, const char *text, GFont font, int kind,
                          int16_t box_x, int16_t box_w, int16_t y, int16_t h, bool muted) {
  const uint8_t *p = (const uint8_t *)text;
  int32_t total = 0;
  while (*p) {
    int16_t n = prv_utf8_len(*p);
    total += prv_adv(kind, p, n);
    p += n;
  }

  int16_t x = (int16_t)(box_x + (box_w - total) / 2);
  p = (const uint8_t *)text;
  while (*p) {
    int16_t n = prv_utf8_len(*p);
    int16_t adv = prv_adv(kind, p, n);
    char one[5] = { 0, 0, 0, 0, 0 };
    for (int16_t i = 0; i < n; ++i) {
      one[i] = (char)p[i];
    }
    const Palette *pal = prv_pal_at((int16_t)(x + adv / 2), (int16_t)(y + h / 2));
    graphics_context_set_text_color(ctx, muted ? pal->muted : pal->ink);
    // GTextOverflowModeFill truncates with an ellipsis exactly like TrailingEllipsis, so a box as
    // narrow as the advance turns ':' or '°' into '…' whenever the real advance rounds up. The box
    // is only the fit test: the glyph still starts at x, so it is widened instead of repositioned.
    graphics_draw_text(ctx, one, font, GRect(x, y, (int16_t)(adv + TEXT_BOX_SLACK), h),
                       GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    x += adv;
    p += n;
  }
}

// GCompOpSet is what applies the PNG alpha; without it the transparent field paints as a box.
// Restore GCompOpAssign afterwards so the text and vector layers keep overwriting normally.
static void prv_draw_bitmap_centred(GContext *ctx, GBitmap *bitmap, GPoint centre) {
  if (!bitmap) {
    return;
  }
  GRect bounds = gbitmap_get_bounds(bitmap);
  GRect dst = GRect(centre.x - bounds.size.w / 2, centre.y - bounds.size.h / 2,
                    bounds.size.w, bounds.size.h);
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  graphics_draw_bitmap_in_rect(ctx, bitmap, dst);
  graphics_context_set_compositing_mode(ctx, GCompOpAssign);
}

// Picks the ink variant for whichever palette the icon centre falls in. In split mode that is
// always the light artwork, because prv_remap_dark_half() inverts it together with everything else.
static void prv_draw_icon(GContext *ctx, int index, GPoint centre) {
  if (index < 0 || index >= IC_COUNT) {
    return;
  }
  const bool dark = prv_pal_at(centre.x, centre.y) == &s_palette_dark;
  prv_draw_bitmap_centred(ctx, s_icons[dark ? 1 : 0][index], centre);
}

static void prv_draw_phone_battery(GContext *ctx, GPoint c) {
  const Palette *pal = prv_pal_at(c.x, c.y);
  const int16_t shell_x = c.x - 16;
  const int16_t shell_y = c.y - 13;
  const int16_t shell_w = 30;
  const int16_t shell_h = 15;
  graphics_context_set_stroke_color(ctx, pal->ink);
  graphics_draw_round_rect(ctx, GRect(shell_x, shell_y, shell_w, shell_h), 3);
  graphics_context_set_fill_color(ctx, pal->ink);
  graphics_fill_rect(ctx, GRect(shell_x + shell_w + 1, c.y - 9, 3, 7), 1, GCornersRight);

  if (s_battery_level >= 0) {
    int16_t inner_w = (int16_t)((shell_w - 6) * s_battery_level / 100);
    GColor fill = s_battery_level <= 15 ? GColorRed
                  : s_battery_level <= 35 ? GColorSunsetOrange
                  : GColorInchworm;
    graphics_context_set_fill_color(ctx, fill);
    graphics_fill_rect(ctx, GRect(shell_x + 3, shell_y + 3, inner_w, shell_h - 6), 1, GCornersAll);
  }
}

// ---------------------------------------------------------------- badges

static const char *prv_slot_label(int32_t slot) {
  switch (slot) {
    case SLOT_STEPS: return s_steps_text;
    case SLOT_PHONE_BATTERY: return s_battery_text;
    case SLOT_WEATHER: return s_weather_text;
    default: return "";
  }
}

static void prv_draw_badges(GContext *ctx) {
  // Collect the assignments that are actually shown. Indexing s_slots by the draw position
  // instead would show an empty circle whenever a leading slot is set to none.
  int32_t chosen[BADGE_COUNT];
  int count = 0;
  for (int i = 0; i < BADGE_COUNT; ++i) {
    if (s_slots[i] != SLOT_NONE) {
      chosen[count++] = s_slots[i];
    }
  }
  if (count == 0) {
    return;
  }

  const int16_t *angles;
  if (count == 1) {
    static const int16_t one[1] = { 0 };
    angles = one;
  } else if (count == 2) {
    static const int16_t two[2] = { -30, 30 };
    angles = two;
  } else {
    static const int16_t three[3] = { -52, 0, 52 };
    angles = three;
  }

  for (int i = 0; i < count; ++i) {
    int32_t angle = (angles[i] * TRIG_MAX_ANGLE) / 360;
    GPoint c = {
      FACE_CENTRE_X + (int16_t)((sin_lookup(angle) * BADGE_ARC_RADIUS) / TRIG_MAX_RATIO),
      FACE_CENTRE_Y + (int16_t)((cos_lookup(angle) * BADGE_ARC_RADIUS) / TRIG_MAX_RATIO),
    };

    // The ring takes the palette of whichever side its centre falls on; it is only 64 px across
    // so splitting the stroke itself would buy nothing.
    const Palette *pal = prv_pal_at(c.x, c.y);
    graphics_context_set_stroke_color(ctx, pal->badge);
    graphics_draw_round_rect(ctx, GRect(c.x - BADGE_RADIUS, c.y - BADGE_RADIUS,
                                        BADGE_RADIUS * 2, BADGE_RADIUS * 2), BADGE_RADIUS);

    if (chosen[i] == SLOT_STEPS) {
      prv_draw_icon(ctx, IC_STEPS, GPoint(c.x, c.y - 9));
    } else if (chosen[i] == SLOT_PHONE_BATTERY) {
      prv_draw_phone_battery(ctx, c);
    } else if (chosen[i] == SLOT_WEATHER) {
      int index = (s_weather_code < 9) ? s_weather_icon[s_weather_code] : IC_UNKNOWN;
      prv_draw_icon(ctx, index, GPoint(c.x, c.y - 9));
    }

    prv_draw_text(ctx, prv_slot_label(chosen[i]), s_badge_font, ADV_BADGE,
                  (int16_t)(c.x - BADGE_RADIUS), BADGE_RADIUS * 2, (int16_t)(c.y + 4), 18, false);
  }
}

// ---------------------------------------------------------------- watch battery

static void prv_draw_watch_battery(GContext *ctx) {
  const int16_t text_x = FACE_CENTRE_X - WB_TEXT_W / 2 + 6;
  prv_draw_text(ctx, s_watch_battery_text, s_badge_font, ADV_BADGE,
                text_x, WB_TEXT_W, WB_Y, 18, true);

  // Small horizontal cell to the left of the percentage.
  const int16_t shell_w = 14;
  const int16_t shell_h = 8;
  const int16_t shell_x = text_x - shell_w - 3;
  const int16_t shell_y = WB_Y + 3;
  const Palette *pal = prv_pal_at((int16_t)(shell_x + shell_w / 2), (int16_t)(shell_y + shell_h / 2));
  graphics_context_set_stroke_color(ctx, pal->muted);
  graphics_draw_round_rect(ctx, GRect(shell_x, shell_y, shell_w, shell_h), 2);
  graphics_context_set_fill_color(ctx, pal->muted);
  graphics_fill_rect(ctx, GRect(shell_x + shell_w + 1, shell_y + 2, 2, 4), 0, GCornerNone);

  BatteryChargeState state = battery_state_service_peek();
#ifdef FACE_PREVIEW_CHARGE
  state.is_charging = true;   // QEMU takes emu-battery --charging but never surfaces it here
#endif
  int16_t fill_w = (int16_t)((shell_w - 4) * state.charge_percent / 100);
  GColor fill = state.charge_percent <= 15 ? GColorRed
                : state.charge_percent <= 35 ? GColorSunsetOrange
                : GColorInchworm;
  graphics_context_set_fill_color(ctx, fill);
  graphics_fill_rect(ctx, GRect(shell_x + 2, shell_y + 2, fill_w, shell_h - 4), 0, GCornerNone);

  // Charging marker, centred on the cell. The artwork is the user's own dot-by-dot 6x12 bolt
  // (icon/charging.png), tinted to ChromeYellow at build time by dev/make_icons.py: measured
  // against the surfaces it crosses, #FFAA00 sits 79 from the white face and 44 from the green
  // fill, where pure #FFFF00 would only be 29 and 6.
  if (state.is_charging) {
    prv_draw_bitmap_centred(ctx, s_charging_icon,
                            GPoint(shell_x + shell_w / 2, shell_y + shell_h / 2));
  }
}

// ---------------------------------------------------------------- second hand

static void prv_draw_hand(GContext *ctx) {
  time_t now = time(NULL);
  int16_t seconds = localtime(&now)->tm_sec;
  int32_t angle = (seconds * TRIG_MAX_ANGLE) / 60;
  int32_t sn = sin_lookup(angle);
  int32_t cs = cos_lookup(angle);

  // One flat quad and nothing else. Adding radius-3 circles at both ends to round it off read
  // as ink blobs on the bar, so the rectangle stands on its own.
  static const int16_t radii[4] = {
    HAND_INNER_RADIUS, HAND_OUTER_RADIUS, HAND_OUTER_RADIUS, HAND_INNER_RADIUS
  };
  static const int16_t offs[4] = {
    -HAND_HALF_WIDTH, -HAND_HALF_WIDTH, HAND_HALF_WIDTH, HAND_HALF_WIDTH
  };
  GPoint pts[4];
  for (int i = 0; i < 4; ++i) {
    pts[i].x = FACE_CENTRE_X + (int16_t)((radii[i] * sn + offs[i] * cs) / TRIG_MAX_RATIO);
    pts[i].y = FACE_CENTRE_Y + (int16_t)((-radii[i] * cs + offs[i] * sn) / TRIG_MAX_RATIO);
  }

  // Colour picked at the bar's own midpoint, so it stays visible whichever half it rides.
  const int16_t mx = (int16_t)(FACE_CENTRE_X + ((sn * ((HAND_INNER_RADIUS + HAND_OUTER_RADIUS) / 2)) / TRIG_MAX_RATIO));
  const int16_t my = (int16_t)(FACE_CENTRE_Y - ((cs * ((HAND_INNER_RADIUS + HAND_OUTER_RADIUS) / 2)) / TRIG_MAX_RATIO));
  graphics_context_set_fill_color(ctx, prv_pal_at(mx, my)->hand);
  GPathInfo info = { .num_points = 4, .points = pts };
  GPath *path = gpath_create(&info);
  if (path) {
    gpath_draw_filled(ctx, path);
    gpath_destroy(path);
  }
}

// ---------------------------------------------------------------- drawing

static void prv_face_draw(Layer *layer, GContext *ctx) {
  prv_update_split();

  // Everything is painted from s_pal, which is the light palette in split mode; the dark half is
  // produced at the end by inverting the frame buffer there.
  graphics_context_set_fill_color(ctx, s_pal->background);
  graphics_fill_rect(ctx, layer_get_bounds(layer), 0, GCornerNone);

  if (prv_hand_should_draw()) {
    prv_draw_hand(ctx);
  }
  prv_draw_badges(ctx);
  prv_draw_watch_battery(ctx);

  prv_draw_text(ctx, s_time_buffer, s_time_font, ADV_TIME, 0, FACE_WIDTH, 34, 80, false);
  prv_draw_text(ctx, s_date_buffer, s_date_font, ADV_DATE, 0, FACE_WIDTH, 116, 30, false);

  if (s_theme_mode == THEME_SPLIT) {
    prv_remap_dark_half(ctx);
  }
}

// ---------------------------------------------------------------- updates

static void prv_update_date_line(void) {
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  char base[12];

  // Both layouts use slashes; Japanese keeps the weekday in kanji without a space. With the
  // year hidden only that component drops, so the separators and the weekday stay put.
  if (s_date_us) {
    strftime(base, sizeof(base), s_hide_year ? "%m/%d" : "%m/%d/%Y", t);
    snprintf(s_date_buffer, sizeof(s_date_buffer), "%s (%s)", base, s_weekday_en[t->tm_wday]);
  } else {
    strftime(base, sizeof(base), s_hide_year ? "%m/%d" : "%Y/%m/%d", t);
    snprintf(s_date_buffer, sizeof(s_date_buffer), "%s(%s)", base, s_weekday_jp[t->tm_wday]);
  }
}

static void prv_update_watch_battery(void) {
  BatteryChargeState state = battery_state_service_peek();
  snprintf(s_watch_battery_text, sizeof(s_watch_battery_text), "%d%%", (int)state.charge_percent);
}

static void prv_update_clock(void) {
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  strftime(s_time_buffer, sizeof(s_time_buffer), "%H:%M", t);
  prv_update_date_line();
}

static void prv_update_steps(void) {
#if defined(PBL_HEALTH)
  HealthValue steps = health_service_sum_today(HealthMetricStepCount);
  if (steps >= 0) {
    snprintf(s_steps_text, sizeof(s_steps_text), "%d", (int)steps);
  }
#endif
}

// Solar and split need re-evaluating at least once a minute, which the tick already gives us.
static void prv_apply_theme(void) {
  bool dark;
  if (s_theme_mode == THEME_SPLIT) {
    dark = false;   // s_pal is only the base; prv_pal_at() overrides it per region
  } else if (s_theme_mode == THEME_SOLAR) {
    time_t now = time(NULL);
    dark = s_has_sun_times && (now < (time_t)s_sunrise || now >= (time_t)s_sunset);
  } else {
    dark = (s_theme_mode == THEME_DARK);
  }

  const Palette *next = dark ? &s_palette_dark : &s_palette_light;
  if (next != s_pal) {
    s_pal = next;
    if (s_window) {
      window_set_background_color(s_window, s_pal->background);
    }
  }
}

// ---------------------------------------------------------------- hand scheduling

static void prv_hand_timer_cb(void *data) {
  // An AppTimer handle is invalid once its callback has run, so drop it before re-arming.
  s_hand_timer = NULL;
  layer_mark_dirty(s_root_layer);
  prv_schedule_hand();
}

// Re-arm on wall-clock boundaries so the hand lands on :00 / :05 / :10 / :15 ... rather than
// drifting with each callback.
static void prv_schedule_hand(void) {
  if (s_hand_mode >= HAND_30S && s_hand_mode <= HAND_5S && prv_hand_should_draw()) {
    uint32_t interval = s_hand_interval_s[s_hand_mode];
    time_t now = time(NULL);
    uint32_t sec = (uint32_t)localtime(&now)->tm_sec;
    uint32_t wait_s = interval - (sec % interval);
    s_hand_timer = app_timer_register(wait_s * 1000, prv_hand_timer_cb, NULL);
  }
}

static void prv_reschedule_hand(void) {
  if (s_hand_timer) {
    app_timer_cancel(s_hand_timer);
    s_hand_timer = NULL;
  }
  prv_schedule_hand();
}

// SECOND_UNIT is the only sub-minute tick unit, and it is used solely for the every-second mode;
// every other sub-minute option wakes through app_timer instead. Under "backlight only", the
// every-second mode also drops to MINUTE_UNIT while the screen is dark, so a face in a sleeve
// does not wake once per second for a hand nobody can see.
static void prv_apply_tick_units(void) {
  bool second_live = (s_hand_mode == HAND_SECOND) && prv_hand_should_draw();
  tick_timer_service_unsubscribe();
  tick_timer_service_subscribe(second_live ? SECOND_UNIT : MINUTE_UNIT, prv_tick_handler);
}

static void prv_tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  prv_update_clock();
  prv_update_watch_battery();
  prv_apply_theme();
  if (units_changed & MINUTE_UNIT) {
    prv_update_steps();
  }
  layer_mark_dirty(s_root_layer);
}

// ---------------------------------------------------------------- appmessage

// MESSAGE_KEY_* are extern uint32_t variables, not constants, so a switch cannot be used.
static void prv_inbox_received(DictionaryIterator *iterator, void *context) {
  bool weather_changed = false;
  bool hand_changed = false;
  bool theme_changed = false;
  bool settings_changed = false;
  Tuple *tuple;

  for (tuple = dict_read_first(iterator); tuple; tuple = dict_read_next(iterator)) {
    if (tuple->key == MESSAGE_KEY_temp_unit && tuple->type == TUPLE_CSTRING) {
      snprintf(s_temp_unit, sizeof(s_temp_unit), "%s", tuple->value->cstring);
      weather_changed = true;
    } else if (tuple->type != TUPLE_INT) {
      continue;
    } else {
      int32_t value = tuple->value->int32;
      if (tuple->key == MESSAGE_KEY_battery) {
        s_battery_level = value;
        snprintf(s_battery_text, sizeof(s_battery_text), "%d%%", (int)value);
      } else if (tuple->key == MESSAGE_KEY_temp_low) {
        s_temp_low = value;
        s_weather_seen = true;
        weather_changed = true;
      } else if (tuple->key == MESSAGE_KEY_temp_high) {
        s_temp_high = value;
        s_weather_seen = true;
        weather_changed = true;
      } else if (tuple->key == MESSAGE_KEY_weather_code) {
        s_weather_code = (uint8_t)value;
      } else if (tuple->key == MESSAGE_KEY_date_us) {
        s_date_us = value != 0;
        settings_changed = true;
        prv_update_date_line();
      } else if (tuple->key == MESSAGE_KEY_hide_year) {
        s_hide_year = value != 0;
        settings_changed = true;
        prv_update_date_line();
      } else if (tuple->key == MESSAGE_KEY_theme_mode) {
        s_theme_mode = (value >= THEME_LIGHT && value <= THEME_SPLIT) ? value : THEME_LIGHT;
        settings_changed = true;
        theme_changed = true;
      } else if (tuple->key == MESSAGE_KEY_hand_mode) {
        if (value >= HAND_NONE && value <= HAND_SECOND && value != s_hand_mode) {
          s_hand_mode = value;
          settings_changed = true;
          hand_changed = true;
        }
      } else if (tuple->key == MESSAGE_KEY_hand_backlight_only) {
        bool next = value != 0;
        if (next != s_hand_backlight_only) {
          s_hand_backlight_only = next;
          settings_changed = true;
          hand_changed = true;
        }
      } else if (tuple->key == MESSAGE_KEY_slot0) {
        s_slots[0] = value;
        settings_changed = true;
      } else if (tuple->key == MESSAGE_KEY_slot1) {
        s_slots[1] = value;
        settings_changed = true;
      } else if (tuple->key == MESSAGE_KEY_slot2) {
        s_slots[2] = value;
        settings_changed = true;
      } else if (tuple->key == MESSAGE_KEY_sunrise) {
        s_sunrise = value;
        s_has_sun_times = true;
        settings_changed = true;
        theme_changed = true;
      } else if (tuple->key == MESSAGE_KEY_sunset) {
        s_sunset = value;
        s_has_sun_times = true;
        settings_changed = true;
        theme_changed = true;
      }
    }
  }

  if (weather_changed && s_weather_seen) {
    snprintf(s_weather_text, sizeof(s_weather_text), "%d~%d%s",
             (int)s_temp_low, (int)s_temp_high, s_temp_unit);
  }
  if (hand_changed) {
    prv_apply_tick_units();
    prv_reschedule_hand();
  }
  if (theme_changed) {
    prv_apply_theme();
  }
  if (settings_changed) {
    prv_save_settings();
  }
  layer_mark_dirty(s_root_layer);
}

// ---------------------------------------------------------------- lifecycle

static void prv_battery_changed(BatteryChargeState charge) {
  prv_update_watch_battery();
  layer_mark_dirty(s_root_layer);
}

// One edge per wake: any non-off state (fully on, on with timeout, fading out) reports on, and
// full-off reports off.
static void prv_backlight_changed(bool on) {
  if (on == s_backlight_on) {
    return;
  }
  s_backlight_on = on;
  if (s_hand_backlight_only) {
    prv_apply_tick_units();
    prv_reschedule_hand();
  }
  layer_mark_dirty(s_root_layer);
}

static void prv_window_load(Window *window) {
  window_set_background_color(window, s_pal->background);

  s_root_layer = window_get_root_layer(window);
  layer_set_update_proc(s_root_layer, prv_face_draw);

  s_time_font = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_TIME_74));
  s_date_font = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_DATE_24));
  s_badge_font = fonts_load_custom_font(resource_get_handle(RESOURCE_ID_FONT_BADGE_14));

#ifdef FACE_PREVIEW
  s_battery_level = 100;
  snprintf(s_battery_text, sizeof(s_battery_text), "100%%");
  s_temp_low = 12;
  s_temp_high = 14;
  s_weather_seen = true;
  s_weather_code = WEATHER_PARTLY_CLOUDY;
  snprintf(s_steps_text, sizeof(s_steps_text), "12345");
  snprintf(s_weather_text, sizeof(s_weather_text), "%d~%d%s",
           (int)s_temp_low, (int)s_temp_high, s_temp_unit);
#endif
#ifdef FACE_PREVIEW_DARK
  s_theme_mode = THEME_DARK;
  s_pal = &s_palette_dark;
  window_set_background_color(window, s_pal->background);
#endif

  prv_load_icons();
  prv_update_clock();
  prv_update_steps();
  prv_update_watch_battery();
  layer_mark_dirty(s_root_layer);
}

static void prv_window_unload(Window *window) {
  prv_unload_icons();
  fonts_unload_custom_font(s_time_font);
  fonts_unload_custom_font(s_date_font);
  fonts_unload_custom_font(s_badge_font);
}

static void prv_init(void) {
  prv_load_settings();   // before anything reads a setting or draws a frame

  app_message_register_inbox_received(prv_inbox_received);
  app_message_open(1024, 128);

  // Seed the backlight state before the first draw so "backlight only" starts out correct.
#ifdef FACE_PREVIEW_LIGHT
  s_backlight_on = true;   // QEMU never lights up, so this exercises the visible-hand branch
#else
  s_backlight_on = light_is_on();
#endif
  prv_apply_theme();
  backlight_service_subscribe(prv_backlight_changed);
  battery_state_service_subscribe(prv_battery_changed);
  prv_apply_tick_units();

  s_window = window_create();
  window_set_window_handlers(s_window, (WindowHandlers){
    .load = prv_window_load,
    .unload = prv_window_unload,
  });
  window_stack_push(s_window, false);

  prv_schedule_hand();
}

static void prv_deinit(void) {
  if (s_hand_timer) {
    app_timer_cancel(s_hand_timer);
    s_hand_timer = NULL;
  }
  tick_timer_service_unsubscribe();
  battery_state_service_unsubscribe();
  backlight_service_unsubscribe();
  window_destroy(s_window);
}

int main(void) {
  prv_init();
  app_event_loop();
  prv_deinit();
}
