// PebbleKit JS for Arc — runs on the phone inside the Pebble mobile app.
//
// Steps and the watch's own battery are read on the watch, so only two sources are fetched
// here, both plugins the mobile app ships itself: phone/phone_state (battery_level) and
// weather/location (today's low/high, condition and sunrise/sunset for the solar theme).

var WEATHER_CODES = {
  sun: 0, partly_cloudy: 1, cloudy: 2, light_rain: 3, heavy_rain: 4,
  light_snow: 5, heavy_snow: 6, rain_and_snow: 7, unknown: 8,
};

var values = {};
// Internal only — must not be merged into `values`, which is sent verbatim as an AppMessage.
var state = { source_unit: '°C' };
var celsius = { low: null, high: null };
var phoneReady = false;

// One message per change. Several sendAppMessage calls inside the same tick drop the last one,
// which is how weather_code used to go missing.
function push() {
  if (!phoneReady) {
    return;
  }
  applyTemperatures();
  var message = {};
  var has = false;
  Object.keys(values).forEach(function (key) {
    if (values[key] !== null && values[key] !== undefined) {
      message[key] = values[key];
      has = true;
    }
  });
  if (!has) {
    return;
  }
  Pebble.sendAppMessage(message,
    function () {},
    function (e) { console.log('sendAppMessage failed: ' + e.message); });
}

function firstInstance(envelope) {
  return (envelope && envelope.instances && envelope.instances[0]) || null;
}

function textOf(property) {
  if (!property) {
    return null;
  }
  // The built-in weather plugin puts condition_code in longText, not shortText.
  if (property.shortText) {
    return property.shortText.text;
  }
  return property.longText ? property.longText.text : null;
}

function numericOf(property) {
  return property && property.numericValue ? property.numericValue : null;
}

function timestampOf(property) {
  return property && property.timestamp ? property.timestamp.value : null;
}

function preference(key, fallback) {
  var stored = localStorage.getItem(key);
  return stored === null ? fallback : stored;
}

// Storage can hold a value written by an older build; anything unrecognised falls back to auto
// rather than reaching the page, where no radio would match it.
function readTempUnit() {
  var unit = preference('temp_unit', 'auto');
  return (unit === 'C' || unit === 'F') ? unit : 'auto';
}

// The single source of truth for both the settings page and the watch message.
function readConfig() {
  return {
    date_us: preference('date_us', '0') === '1',
    hide_year: preference('hide_year', '0') === '1',
    theme_mode: parseInt(preference('theme_mode', '0'), 10),
    hand_mode: parseInt(preference('hand_mode', '5'), 10),
    hand_backlight_only: preference('hand_backlight_only', '1') === '1',
    slots: [
      parseInt(preference('slot0', '1'), 10),
      parseInt(preference('slot1', '2'), 10),
      parseInt(preference('slot2', '3'), 10),
    ],
  };
}

function writeConfig(config) {
  var next = readConfig();
  if (typeof config.date_us === 'boolean') {
    next.date_us = config.date_us;
    localStorage.setItem('date_us', config.date_us ? '1' : '0');
  }
  if (typeof config.hide_year === 'boolean') {
    next.hide_year = config.hide_year;
    localStorage.setItem('hide_year', config.hide_year ? '1' : '0');
  }
  if (typeof config.theme_mode === 'number' && config.theme_mode >= 0 && config.theme_mode <= 3) {
    next.theme_mode = config.theme_mode;
    localStorage.setItem('theme_mode', String(config.theme_mode));
  }
  if (typeof config.hand_mode === 'number' && config.hand_mode >= 0 && config.hand_mode <= 5) {
    next.hand_mode = config.hand_mode;
    localStorage.setItem('hand_mode', String(config.hand_mode));
  }
  if (typeof config.hand_backlight_only === 'boolean') {
    next.hand_backlight_only = config.hand_backlight_only;
    localStorage.setItem('hand_backlight_only', config.hand_backlight_only ? '1' : '0');
  }
  if (Array.isArray(config.slots)) {
    config.slots.forEach(function (slot, index) {
      if (index < 3 && typeof slot === 'number' && slot >= 0 && slot <= 3) {
        next.slots[index] = slot;
        localStorage.setItem('slot' + index, String(slot));
      }
    });
  }
  if (config.temp_unit === 'auto' || config.temp_unit === 'C' || config.temp_unit === 'F') {
    localStorage.setItem('temp_unit', config.temp_unit);
  }
  return next;
}

// The plugin reports whichever unit the user picked on the phone; keep Celsius internally so
// the face's own C/F choice can convert either way.
function applyTemperatures() {
  if (celsius.low === null && celsius.high === null) {
    return;
  }
  var choice = readTempUnit();
  if (choice === 'auto') {
    choice = state.source_unit === '°F' ? 'F' : 'C';
  }
  var toDisplay = function (c) {
    return c === null ? null : (choice === 'F' ? Math.round(c * 9 / 5 + 32) : Math.round(c));
  };
  if (celsius.low !== null) {
    values.temp_low = toDisplay(celsius.low);
  }
  if (celsius.high !== null) {
    values.temp_high = toDisplay(celsius.high);
  }
  values.temp_unit = choice === 'F' ? '°F' : '°C';
}

function sendConfig(config) {
  values.date_us = config.date_us ? 1 : 0;
  values.hide_year = config.hide_year ? 1 : 0;
  values.theme_mode = config.theme_mode;
  values.hand_mode = config.hand_mode;
  values.hand_backlight_only = config.hand_backlight_only ? 1 : 0;
  values.slot0 = config.slots[0];
  values.slot1 = config.slots[1];
  values.slot2 = config.slots[2];
}

Pebble.addEventListener('ready', function () {
  phoneReady = true;
  sendConfig(readConfig());
  subscribeBattery();
  subscribeWeather();
  push();
});

function subscribeBattery() {
  Pebble.subscribeToSource({
    category: 'phone',
    item: 'phone_state',
    properties: ['battery_level'],
    onData: function (envelope) {
      var instance = firstInstance(envelope);
      if (!instance) {
        return;
      }
      var reading = numericOf(instance.properties.battery_level);
      var level = reading ? reading.value : parseInt(textOf(instance.properties.battery_level), 10);
      if (level !== null && !isNaN(level)) {
        values.battery = level;
        push();
      }
    },
    onError: function (err) {
      console.log('phone_state unavailable: ' + err.code + ' ' + err.message);
    },
  });
}

function subscribeWeather() {
  Pebble.subscribeToSource({
    category: 'weather',
    item: 'location',
    properties: ['low', 'high', 'condition_code', 'sunrise', 'sunset'],
    onData: function (envelope) {
      var instance = firstInstance(envelope);
      if (!instance) {
        return;
      }
      var props = instance.properties;
      var high = numericOf(props.high);
      var low = numericOf(props.low);
      var unit = high && high.unit === '°F' ? '°F' : '°C';
      state.source_unit = unit;

      var toCelsius = function (value) {
        return unit === '°F' ? (value - 32) * 5 / 9 : value;
      };
      if (low) {
        celsius.low = toCelsius(low.value);
      }
      if (high) {
        celsius.high = toCelsius(high.value);
      }

      var code = textOf(props.condition_code);
      if (code && WEATHER_CODES.hasOwnProperty(code)) {
        values.weather_code = WEATHER_CODES[code];
      }
      // The watch evaluates day/night itself from these, so it stays correct between refreshes.
      var sunrise = timestampOf(props.sunrise);
      var sunset = timestampOf(props.sunset);
      if (sunrise !== null) {
        values.sunrise = sunrise;
      }
      if (sunset !== null) {
        values.sunset = sunset;
      }
      push();
    },
    onError: function (err) {
      console.log('weather unavailable: ' + err.code + ' ' + err.message);
    },
  });
}

// A bundled configPage messages us here. configPage replaces the legacy showConfiguration /
// webviewclosed flow entirely, so the pebblejs://close# redirect would be discarded.
// Every branch must call e.respond, or the page waits out CONFIG_MESSAGE_TIMEOUT (30s).
Pebble.addEventListener('configmessage', function (e) {
  var message = (e && e.data) || {};

  if (message.type === 'getState') {
    var config = readConfig();
    e.respond({
      date_us: config.date_us,
      hide_year: config.hide_year,
      theme_mode: config.theme_mode,
      hand_mode: config.hand_mode,
      hand_backlight_only: config.hand_backlight_only,
      slots: config.slots,
      temp_unit: readTempUnit(),
    });
    return;
  }

  if (message.type === 'set') {
    var next = writeConfig(message.config || {});
    sendConfig(next);
    push();
    e.respond({
      date_us: next.date_us,
      hide_year: next.hide_year,
      theme_mode: next.theme_mode,
      hand_mode: next.hand_mode,
      hand_backlight_only: next.hand_backlight_only,
      slots: next.slots,
      temp_unit: readTempUnit(),
    });
    return;
  }

  e.respond({ error: 'unknown message type: ' + message.type });
});
