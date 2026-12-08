// Settings: one versioned object with the same shape as CONFIG in index.js, kept in the
// phone's localStorage. The settings page reads and writes it through index.js; anything
// it saves is checked here first, with the rules the watch itself applies.

var COLORS = require('./colors');

// Data format version 1 (not yet released publicly: changes until then stay version 1). Each
// preset's face is stored as rows of items (see "the stored face" below).
var VERSION = 1;

// Sizes that fit their boxes on the face, not only the watch's 8-byte buffers: a zone label
// box takes 3 characters of the 24 px font, the badge gap 4 of the 14 px font.
var LABEL = /^[A-Z0-9]{1,3}$/;            // codes of time rows, place weather and the Main Clock's places
var MAX_Z = 7, MAX_W = 4;                 // time rows, place-weather rows (the watch's MAX_Z / MAX_W)
var ICON_KINDS = ['daynight', 'weather', 'none', 'dayOffset'];   // dayOffset: +1 / -1 against the Main Clock's date (no weather)
var MAIN_MODES = ['local', 'home', 'fixed'];
var TZ_NAME = /^(UTC|[A-Za-z]+(\/[A-Za-z0-9_+\-]+){1,2})$/;   // an IANA zone name as Open-Meteo gives it (Area/City)
var BADGE_TEXT = /^[\x20-\x7E]{0,50}$/;     // printable ASCII; wider than the gap scrolls in a Glance
var SLOTS = 8;
// The watch models: the round one (Round 2) can have a 9th row, the short pieces of the circle
// at the top and bottom becoming rows (a face of 9 rows); only the Time 2 measures heart rate.
// A model this version does not know is treated as the Time 2.
var MODELS = {
  emery: { name: 'emery', round: false, heartRate: true, color: true, maxSlots: 8, w: 200, h: 228 },
  gabbro: { name: 'gabbro', round: true, heartRate: false, color: true, maxSlots: 9, w: 260, h: 260 },
  flint: { name: 'flint', round: false, heartRate: false, color: false, maxSlots: 6, w: 144, h: 168 }   // Pebble 2 Duo: black and white
};
function model(platform) { return has(MODELS, platform) ? MODELS[platform] : MODELS.emery; }
var HR_ITEMS = ['heartRate', 'heartRateAvg', 'heartRateRange'];
var NO_HR_ITEMS = ['steps', 'activeTime', 'calories', 'distance', 'sleep', 'deepSleep', 'stepsTypical'];   // what takes a heart rate item's place
// Slot rows ('H' in the layout, up to 3): a row has 1, 2 or 3 slots, each holding an item:
// one slot sits on the left; two on the left and right; three on the left, middle and
// right. Saved [left, middle, right] rows with '' gaps (the earlier form) are read as the
// items they hold. ITEMS is in the order of the watch's ids (IT_HR = 1 ... IT_STEPS_LEFT = 35
// in main.c). Each item shows at most once on the face.
var ITEMS = ['heartRate', 'steps', 'distance', 'calories', 'sleep', 'battery', 'status',
             'activeTime', 'heartRateAvg', 'heartRateRange', 'deepSleep', 'stepsTypical',
             'day', 'badge', 'date',
             'dayLong', 'month', 'monthLong', 'dayNum', 'week', 'year', 'fullDate', 'isoDate',
             'weatherIcon', 'weatherCond', 'temperature',
             'sun', 'rain', 'hiLo', 'aqi', 'zone1', 'zone2', 'countdown', 'stepsGoal', 'stepsLeft',
             // compact forms: time rows 3-6 (zone1, zone2 above), place weather, the next meeting's time
             'zone3', 'zone4', 'zone5', 'zone6', 'place1', 'place2', 'place3', 'place4', 'meeting',
             'weatherHere',    // weather here's compact form: icon and temperature
             'notifications', 'text'];   // the phone's notifications (bell + count), the text, compact
var MAX_ZONES = 6, MAX_PLACES = 4;
var LABEL_KINDS = ['heartRate', 'steps', 'rain', 'sun'];
var MEETING_LEADS = [0, 5, 10, 15, 30, 60];   // minutes; 0: no warning
var STATUS_ICONS = ['bluetooth', 'dnd', 'charging'];   // what the status item can show
var REFRESH = { weather: [10, 15, 30, 60, 120], calendar: [5, 10, 15, 30, 60], heartRate: [0, 1, 2, 5, 10], health: [0, 10, 60] };   // minutes (health: seconds, 0 auto)   // items with an icon that can show letters instead   // compact time zones and place weather (the watch's MAX_SZ, MAX_W)
var MAX_ROWS = 7;   // every row can be a slot row (8 rows, at least one for the Main Clock)
var DEFAULT_ROWS = [['day', 'badge', 'date'], ['heartRate', 'status', 'battery'], ['steps', 'distance'], ['sleep', 'calories']];
function rowCount(layout) { return typeof layout === 'string' ? layout.split('H').length - 1 : 0; }
// Rows for a layout: the given ones, cut or filled up with defaults whose items are free.
// Each new row takes the first default row with items still free (or the first free item).
function fitRows(rows, layout) {
  var out = (isArray(rows) ? rows : []).slice(0, rowCount(layout)).map(function (r) { return isArray(r) ? r.slice() : r; });
  var used = [].concat.apply([], out.filter(isArray));
  while (out.length < rowCount(layout)) {
    var row = null;
    DEFAULT_ROWS.forEach(function (d) {
      var f = d.filter(function (x) { return used.indexOf(x) < 0; });
      if (!row && f.length) row = f;
    });
    if (!row) row = ITEMS.filter(function (x) { return used.indexOf(x) < 0; }).slice(0, 1);
    used = used.concat(row);
    out.push(row);
  }
  return out;
}

function clone(o) { return JSON.parse(JSON.stringify(o)); }

// Display and behaviour options, with the values a settings object without them gets
// ("auto" = from the phone or the watch). Settings saved before these existed still load.
var OPTION_DEFAULTS = {
  units: { clock: 'auto', temp: 'auto', date: 'auto' },
  seconds: 'glance',                    // 'off' | 'glance' (during a Glance) | 'always'
  clockStatus: false,                   // Bluetooth lost and charging icons beside the large time while no seconds show
  dndIcon: false,                       // the Main Clock shows Do Not Disturb as an icon, not DND
  // Glance: what a wrist shake brings up, for `minutes` (0.25 is 15 s). `buzz` is the 1/2 buzz at :00
  // while the seconds show; `scroll` scrolls long text (calendar title, badge).
  glance: { on: true, minutes: 1, scroll: true, battery: true, heartRate: true, buzz: true },
  calendarBuzz: true,                   // the warning and start buzz for meetings
  meetingLead: 15,                      // the meeting warning (buzz and highlight), minutes before it starts; 0 none
  cityRows: 'weather',                  // 12 h only: 'weather' (day/night + temp) or 'ampm'
  timeAlign: 'left',                    // 'center' only in 12 h, or 24 h with seconds off (the watch decides)
  battery: 'icon',                      // 'icon' or 'number'
  leadingZero: true,                    // 09:05 (on) or 9:05, in 12 h and 24 h
  colonAccent: true,                    // the times' colon in the accent (Main Clock, time rows): reads well on every background
  colonBlink: false,                    // every time's colon blinks while the seconds show
  light: false,                         // the Pebble 2 Duo (black and white): black on white instead of white on black
  textLabels: [],                       // items shown with letters instead of their icon: heartRate, steps, rain, sun
  notifCount: true,                     // the notifications row shows the count
  statusHide: [],                       // status icons switched off: bluetooth, dnd, charging
  // how often data is fetched or measured, in minutes: weather (overnight 2x and 4x), a private
  // build's calendar server, heart rate outside a Glance (0: the watch's own, about 10 min);
  // the health items in seconds: 0 auto (as the watch reports), 10 or 60
  refresh: { weather: 30, calendar: 15, heartRate: 0, health: 0 },
  calendarSource: 'auto',               // next meeting: 'auto' (a private build's server if any, else the phone), 'phone', 'server'
  text: '',                             // the text complication: up to 24 plain characters
  // The two compact time zones (slot items zone1, zone2): places like time rows.
  // Compact time rows (zone1-6) and compact place weather (place1-4): their places, by number.
  zoneItems: [
    { code: 'LON', tz: 'Europe/London', city: { name: 'London', lat: 51.5072, lon: -0.1276 } },
    { code: 'SYD', tz: 'Australia/Sydney', city: { name: 'Sydney', lat: -33.8688, lon: 151.2093 } },
    { code: 'NYC', tz: 'America/New_York', city: { name: 'New York', lat: 40.7128, lon: -74.0060 } },
    { code: 'TYO', tz: 'Asia/Tokyo', city: { name: 'Tokyo', lat: 35.6762, lon: 139.6503 } },
    { code: 'PAR', tz: 'Europe/Paris', city: { name: 'Paris', lat: 48.8566, lon: 2.3522 } },
    { code: 'DXB', tz: 'Asia/Dubai', city: { name: 'Dubai', lat: 25.2048, lon: 55.2708 } }
  ],
  placeItems: [
    { code: 'LON', tz: 'Europe/London', city: { name: 'London', lat: 51.5072, lon: -0.1276 } },
    { code: 'NYC', tz: 'America/New_York', city: { name: 'New York', lat: 40.7128, lon: -74.0060 } },
    { code: 'TYO', tz: 'Asia/Tokyo', city: { name: 'Tokyo', lat: 35.6762, lon: 139.6503 } },
    { code: 'SYD', tz: 'Australia/Sydney', city: { name: 'Sydney', lat: -33.8688, lon: 151.2093 } }
  ],
  countdown: { label: '', at: '' },     // label up to 3 characters; at 'YYYY-MM-DDTHH:MM' phone time ('' none)
  clockItem: '',                        // the item to the right of the small Main Clock ('' none; not a compact time or place)
  stepsGoal: 0,                         // steps a day, or 0: a typical day on this watch
  lowPower: 20,                         // low power mode below this battery level (%), 0 off
  aqi: 'eu',                            // air quality scale: 'eu' (European AQI) or 'us' (US AQI)
  // A happy face instead of the sun on a clear day: the weather row, and the weather slot items
  // (time rows and place weather carry their own `happyClear`).
  rainWarn: 60,                         // the weather row warns of rain from this chance (%), 0 never
  rainBuzz: false,                      // and buzzes once when a warning starts
  weatherHere: { happyClear: false },
  weatherItems: { happyClear: false },
  colors: { bg: 'black', accent: 'red', mode: 'fixed' }   // see colors.js
};
var CHOICES = {
  clock: ['auto', '24', '12'], temp: ['auto', 'C', 'F'], date: ['auto', 'DM', 'MD'],
  seconds: ['off', 'glance', 'always'], glanceMinutes: [0.25, 0.5, 1, 2, 3], cityRows: ['weather', 'ampm'], timeAlign: ['left', 'center'], battery: ['icon', 'number'], lowPower: [0, 10, 20, 30]
};

// A copy with every missing option filled from OPTION_DEFAULTS (present values untouched).
function withDefaults(s) {
  var o = clone(s);
  // Only a missing group is filled; one of the wrong type stays, for validate() to refuse.
  function plain(v) { return !!v && typeof v === 'object' && !isArray(v); }
  if (o.units === undefined) o.units = {};
  if (plain(o.units)) ['clock', 'temp', 'date'].forEach(function (k) { if (o.units[k] === undefined) o.units[k] = OPTION_DEFAULTS.units[k]; });
  if (o.seconds === undefined) o.seconds = OPTION_DEFAULTS.seconds;
  if (o.seconds === 'status') { o.seconds = 'glance'; o.clockStatus = true; }   // 2.0.2 had the icons as a seconds choice
  if (o.glance === undefined) o.glance = {};
  if (plain(o.glance)) {
    Object.keys(OPTION_DEFAULTS.glance).forEach(function (k) { if (o.glance[k] === undefined) o.glance[k] = OPTION_DEFAULTS.glance[k]; });
  }
  if (o.calendarBuzz === undefined) o.calendarBuzz = OPTION_DEFAULTS.calendarBuzz;
  if (o.meetingLead === undefined) o.meetingLead = OPTION_DEFAULTS.meetingLead;
  if (o.cityRows === undefined) o.cityRows = OPTION_DEFAULTS.cityRows;
  if (o.timeAlign === undefined) o.timeAlign = OPTION_DEFAULTS.timeAlign;
  if (o.battery === undefined) o.battery = OPTION_DEFAULTS.battery;
  if (o.leadingZero === undefined) o.leadingZero = OPTION_DEFAULTS.leadingZero;
  if (o.statusHide === undefined) o.statusHide = [];
  if (o.refresh === undefined) o.refresh = {};
  if (o.refresh && typeof o.refresh === 'object' && !isArray(o.refresh)) Object.keys(OPTION_DEFAULTS.refresh).forEach(function (k) { if (o.refresh[k] === undefined) o.refresh[k] = OPTION_DEFAULTS.refresh[k]; });
  ['clockStatus', 'dndIcon', 'colonAccent', 'colonBlink', 'light', 'calendarSource', 'text', 'notifCount'].forEach(function (k) { if (o[k] === undefined) o[k] = OPTION_DEFAULTS[k]; });
  if (o.textLabels === undefined) o.textLabels = [];
  ['rainWarn', 'rainBuzz', 'clockItem', 'zoneItems', 'placeItems', 'countdown', 'stepsGoal', 'lowPower', 'aqi', 'weatherHere', 'weatherItems'].forEach(function (k) { if (o[k] === undefined) o[k] = clone(OPTION_DEFAULTS[k]); });
  ['zoneItems', 'placeItems'].forEach(function (k) {   // fewer places than numbers: the rest from the defaults
    if (isArray(o[k])) for (var i = o[k].length; i < OPTION_DEFAULTS[k].length; i++) o[k].push(clone(OPTION_DEFAULTS[k][i]));
  });
  if (o.colors === undefined) o.colors = clone(OPTION_DEFAULTS.colors);
  if (o.slotRows === undefined) o.slotRows = fitRows([], o.layout);
  return o;
}

// Own keys only: a name like 'constructor' must not count as a city, zone or icon.
function has(o, k) { return typeof k === 'string' && Object.prototype.hasOwnProperty.call(o, k); }

function label(v) { return typeof v === 'string' && LABEL.test(v); }

function isNum(v, lo, hi) { return typeof v === 'number' && isFinite(v) && v >= lo && v <= hi; }

// A place: { code, tz, city: { name, lat, lon } | null }. Its zone must be one the phone can
// work out by itself (tzRules), or come with a city, whose weather reply carries the offset.
function placeErrors(p, where, tzRules, needCity) {
  if (!p || typeof p !== 'object' || isArray(p)) return [where + ': missing'];
  var e = [];
  if (!label(p.code)) e.push(where + ': code must be 1-3 capital letters or digits');
  var c = p.city;
  if (c !== null && c !== undefined) {
    if (typeof c !== 'object' || isArray(c) || typeof c.name !== 'string' || c.name.length > 60 ||
        !isNum(c.lat, -90, 90) || !isNum(c.lon, -180, 180)) e.push(where + ': bad city');
  } else if (needCity) e.push(where + ': needs a city');
  if (typeof p.tz !== 'string' || !(has(tzRules, p.tz) || (c && TZ_NAME.test(p.tz)))) e.push(where + ': unknown time zone ' + p.tz);
  return e;
}
// A countdown's saved instant: whole seconds, and its date and time somewhere on Earth
// (within 14 hours either side of the same wall time in UTC).
function cdInstantOK(cd) {
  if (!isNum(cd.utc, 0, 0x7fffffff) || cd.utc % 1 || !realDateTime(cd.at)) return false;
  var m = /^(\d{4})-(\d\d)-(\d\d)T(\d\d):(\d\d)$/.exec(cd.at);
  var wall = Date.UTC(+m[1], +m[2] - 1, +m[3], +m[4], +m[5]) / 1000;
  return Math.abs(cd.utc - wall) <= 14 * 3600;
}
// The compact place weather items on the face (place1-4), in number order.
function usedPlaces(rows) {
  var out = [];
  (isArray(rows) ? rows : []).forEach(function (r) { (isArray(r) ? r : []).forEach(function (x) { if (/^place\d$/.test(x) && out.indexOf(x) < 0) out.push(x); }); });
  return out.sort();
}
// 'YYYY-MM-DDTHH:MM' that names a real moment from 1970 to 2037 (no 31 February).
function realDateTime(v) {
  var m = /^(\d{4})-(\d\d)-(\d\d)T(\d\d):(\d\d)$/.exec(v);
  if (!m || +m[1] < 1970 || +m[1] > 2037 || +m[4] > 23 || +m[5] > 59) return false;
  var d = new Date(Date.UTC(+m[1], +m[2] - 1, +m[3]));
  return d.getUTCMonth() === +m[2] - 1 && d.getUTCDate() === +m[3];
}
function count(l, ch) { return typeof l === 'string' ? l.split(ch).length - 1 : 0; }

// The watch's layout_ok: 8 known letters (9 with the round watch's extra row), each complication at most once (E may repeat),
// the big time on exactly 2 adjacent slots.
function layoutOK(l) {
  if (typeof l !== 'string' || (l.length !== SLOTS && l.length !== SLOTS + 1) || !/^[TMLZWKHENX]+$/.test(l)) return false;   // 9: the extra row
  var once = 'LKMNX';   // N notifications, X text: once each
  for (var i = 0; i < once.length; i++) if (count(l, once[i]) > 1) return false;
  if (rowCount(l) > MAX_ROWS || count(l, 'Z') > MAX_Z || count(l, 'W') > MAX_W) return false;
  if (count(l, 'M') === 1) return count(l, 'T') === 0;      // one Main Clock: small,
  return count(l, 'T') === 2 && l.indexOf('TT') >= 0;       // or big on 2 adjacent rows
}

function isArray(a) { return Object.prototype.toString.call(a) === '[object Array]'; }

// Problems with a settings object, as short English strings (empty when it is fine).
// `tzRules` are the known time zones, `icons` the badge icon names.
function validate(s, tzRules, icons) {
  var errors = [];
  function err(m) { errors.push(m); }
  if (!s || typeof s !== 'object') return ['not an object'];

  var m = s.main;
  if (!m || typeof m !== 'object' || isArray(m) || MAIN_MODES.indexOf(m.mode) < 0) err('main: mode one of ' + MAIN_MODES.join(', '));
  else {
    if (m.mode === 'home') placeErrors(m.home, 'main.home', tzRules, false).forEach(err);
    if (m.mode === 'fixed') placeErrors(m.fixed, 'main.fixed', tzRules, false).forEach(err);
  }
  if (!isArray(s.timeRows) || s.timeRows.length !== count(s.layout, 'Z')) err('timeRows: one per time row in the layout');
  else s.timeRows.forEach(function (r, i) {
    var w = 'time row ' + (i + 1);
    placeErrors(r, w, tzRules, false).forEach(err);
    if (r && typeof r.weather !== 'boolean') err(w + ': weather on or off');
    if (r && ICON_KINDS.indexOf(r.icon) < 0) err(w + ': icon one of ' + ICON_KINDS.join(', '));
    if (r && r.happyClear !== undefined && typeof r.happyClear !== 'boolean') err(w + ': happy face on or off');
  });
  if (!isArray(s.weatherRows) || s.weatherRows.length !== count(s.layout, 'W')) err('weatherRows: one per place weather in the layout');
  else s.weatherRows.forEach(function (r, i) {
    if (r && r.happyClear !== undefined && typeof r.happyClear !== 'boolean') err('place weather ' + (i + 1) + ': happy face on or off');
    var e = placeErrors(r, 'place weather ' + (i + 1), tzRules, true);
    e.filter(function (x) { return x.indexOf('time zone') < 0; }).forEach(err);   // weather only: the zone does not matter
  });

  if (!s.badge || typeof s.badge !== 'object') err('badge: missing');
  else {
    if (s.badge.icon !== '' && !has(icons, s.badge.icon)) err('badge: unknown icon ' + s.badge.icon);
    // About 4 characters fit the gap; longer text is clipped and scrolls during a Glance.
    if (typeof s.badge.text !== 'string' || !BADGE_TEXT.test(s.badge.text)) err('badge: text up to 50 plain characters');
  }

  if (!layoutOK(s.layout)) err('layout: 8 slots (9 with the extra row), one Main Clock (large on 2 adjacent ones, or small), up to 7 time rows, 4 place weather, 7 slot rows, others at most once');
  var rows = s.slotRows, seenItem = {};
  if (!isArray(rows) || rows.length !== rowCount(s.layout)) err('slotRows: one per slot row in the layout');
  else rows.forEach(function (r, i) {
    if (!isArray(r) || r.length < 1 || r.length > 3) { err('slotRows ' + (i + 1) + ': 1, 2 or 3 items'); return; }
    r.forEach(function (x) {
      if (ITEMS.indexOf(x) < 0) err('slotRows ' + (i + 1) + ': unknown item ' + x);
      else if (seenItem[x]) err('slotRows: ' + x + ' shows twice');
      seenItem[x] = true;
    });
  });

  function oneOf(v, list, where) { if (list.indexOf(v) < 0) err(where + ': one of ' + list.join(', ')); }
  var u = s.units;
  if (!u || typeof u !== 'object' || isArray(u)) err('units: missing');
  else { oneOf(u.clock, CHOICES.clock, 'units.clock'); oneOf(u.temp, CHOICES.temp, 'units.temp'); oneOf(u.date, CHOICES.date, 'units.date'); }
  oneOf(s.seconds, CHOICES.seconds, 'seconds');
  oneOf(s.lowPower, CHOICES.lowPower, 'lowPower');
  var g = s.glance;
  if (!g || typeof g !== 'object' || isArray(g) ||
      !['on', 'scroll', 'battery', 'heartRate', 'buzz'].every(function (k) { return typeof g[k] === 'boolean'; })) err('glance: on, scroll, battery, heartRate and buzz on or off');
  else oneOf(g.minutes, CHOICES.glanceMinutes, 'glance.minutes');
  if (typeof s.calendarBuzz !== 'boolean') err('calendarBuzz: on or off');
  if (MEETING_LEADS.indexOf(s.meetingLead) < 0) err('meetingLead: one of ' + MEETING_LEADS.join(', ') + ' minutes');
  oneOf(s.cityRows, CHOICES.cityRows, 'cityRows');
  oneOf(s.timeAlign, CHOICES.timeAlign, 'timeAlign');
  oneOf(s.battery, CHOICES.battery, 'battery');
  if (typeof s.leadingZero !== 'boolean') err('leadingZero: on or off');
  ['clockStatus', 'dndIcon', 'colonAccent', 'colonBlink', 'light', 'notifCount'].forEach(function (k) { if (typeof s[k] !== 'boolean') err(k + ': on or off'); });
  if (!isArray(s.statusHide) || !s.statusHide.every(function (k, i) { return STATUS_ICONS.indexOf(k) >= 0 && s.statusHide.indexOf(k) === i; }))
    err('statusHide: some of ' + STATUS_ICONS.join(', '));
  var rf = s.refresh;
  if (!rf || typeof rf !== 'object' || isArray(rf) || REFRESH.weather.indexOf(rf.weather) < 0 || REFRESH.calendar.indexOf(rf.calendar) < 0 || REFRESH.heartRate.indexOf(rf.heartRate) < 0 || REFRESH.health.indexOf(rf.health) < 0)
    err('refresh: weather ' + REFRESH.weather.join('/') + ', calendar ' + REFRESH.calendar.join('/') + ', heart rate ' + REFRESH.heartRate.join('/') + ' minutes, health ' + REFRESH.health.join('/') + ' seconds (0 auto)');
  if (!isArray(s.textLabels) || !s.textLabels.every(function (k, i) { return LABEL_KINDS.indexOf(k) >= 0 && s.textLabels.indexOf(k) === i; }))
    err('textLabels: some of ' + LABEL_KINDS.join(', '));
  oneOf(s.calendarSource, ['auto', 'phone', 'server'], 'calendarSource');
  if (typeof s.text !== 'string' || !/^[\x20-\x7E]{0,24}$/.test(s.text)) err('text: up to 24 plain characters');
  if (!isArray(s.zoneItems) || s.zoneItems.length !== MAX_ZONES) err('zoneItems: ' + MAX_ZONES + ' places');
  else s.zoneItems.forEach(function (p, i) { placeErrors(p, 'zoneItems ' + (i + 1), tzRules, false).forEach(err); });
  if (!isArray(s.placeItems) || s.placeItems.length !== MAX_PLACES) err('placeItems: ' + MAX_PLACES + ' places');
  else s.placeItems.forEach(function (p, i) {
    placeErrors(p, 'placeItems ' + (i + 1), tzRules, true).filter(function (x) { return x.indexOf('time zone') < 0; }).forEach(err);   // weather only
    if (p && p.happyClear !== undefined && typeof p.happyClear !== 'boolean') err('placeItems ' + (i + 1) + ': happy face on or off');
  });
  // place weather, full width and compact, share the watch's 4 rows: compact N sits after the full ones
  if (isArray(s.slotRows) && isArray(s.weatherRows)) {
    if (s.weatherRows.length + usedPlaces(s.slotRows).length > MAX_W) err('slotRows: place weather, full width and compact, up to ' + MAX_W);
  }
  var cd = s.countdown;
  if (!cd || typeof cd !== 'object' || isArray(cd) || typeof cd.label !== 'string' || !/^[A-Z0-9]{0,3}$/.test(cd.label) ||
      typeof cd.at !== 'string' || (cd.at !== '' && !realDateTime(cd.at)) || (cd.utc !== undefined && !cdInstantOK(cd)))
    err('countdown: label up to 3 capital letters or digits, at a real date and time up to 2037');
  if (s.stepsGoal !== 0 && !isNum(s.stepsGoal, 1000, 100000)) err('stepsGoal: 0 (a typical day) or 1000-100000 steps');
  else if (s.stepsGoal % 1) err('stepsGoal: whole steps');
  oneOf(s.aqi, ['eu', 'us'], 'aqi');
  oneOf(s.rainWarn, [0, 40, 60, 80], 'rainWarn');
  if (typeof s.rainBuzz !== 'boolean') err('rainBuzz: on or off');
  if (s.clockItem !== '' && (ITEMS.indexOf(s.clockItem) < 0 || /^(zone|place)\d$/.test(s.clockItem))) err('clockItem: an item, or none');
  else if (seenItem[s.clockItem] && count(s.layout, 'M')) err('clockItem: ' + s.clockItem + ' shows twice');
  ['weatherHere', 'weatherItems'].forEach(function (k) {
    var v = s[k];
    if (!v || typeof v !== 'object' || isArray(v) || typeof v.happyClear !== 'boolean') err(k + ': happy face on or off');
  });
  COLORS.validate(s.colors).forEach(err);
  return errors;
}

// Only the fields the face uses, plus the version: what is stored and exported.
// Fields this version does not know (written by a newer one) are kept, so a save here does not
// lose them.
function normalize(s) {
  var known = {
    version: VERSION,
    main: clone(s.main), timeRows: clone(s.timeRows), weatherRows: clone(s.weatherRows),
    badge: clone(s.badge), layout: s.layout, slotRows: clone(s.slotRows),
    units: clone(s.units), seconds: s.seconds,
    glance: { on: s.glance.on, minutes: s.glance.minutes, scroll: s.glance.scroll, battery: s.glance.battery,
              heartRate: s.glance.heartRate, buzz: s.glance.buzz },
    lowPower: s.lowPower, calendarBuzz: s.calendarBuzz, meetingLead: s.meetingLead, cityRows: s.cityRows, timeAlign: s.timeAlign, battery: s.battery,
    leadingZero: s.leadingZero, clockStatus: s.clockStatus, dndIcon: s.dndIcon, colonAccent: s.colonAccent, colonBlink: s.colonBlink, light: s.light, textLabels: s.textLabels.slice(), notifCount: s.notifCount, statusHide: s.statusHide.slice(),
    refresh: { weather: s.refresh.weather, calendar: s.refresh.calendar, heartRate: s.refresh.heartRate, health: s.refresh.health }, calendarSource: s.calendarSource, text: s.text,
    zoneItems: clone(s.zoneItems), placeItems: clone(s.placeItems), countdown: s.countdown.utc ? { label: s.countdown.label, at: s.countdown.at, utc: s.countdown.utc } : { label: s.countdown.label, at: s.countdown.at }, stepsGoal: s.stepsGoal, aqi: s.aqi, rainWarn: s.rainWarn, rainBuzz: s.rainBuzz, clockItem: s.clockItem,
    weatherHere: { happyClear: s.weatherHere.happyClear }, weatherItems: { happyClear: s.weatherItems.happyClear },
    colors: s.colors.bg === COLORS.CUSTOM
      ? { bg: s.colors.bg, accent: s.colors.accent, mode: s.colors.mode, allAccent: !!s.colors.allAccent,
          custom: { bg: s.colors.custom.bg.toUpperCase(), text: s.colors.custom.text.toUpperCase(), accent: s.colors.custom.accent.toUpperCase() } }
      : merge({ bg: s.colors.bg, accent: s.colors.accent, mode: s.colors.mode, allAccent: !!s.colors.allAccent },
              merge(isArray(s.colors.skip) && s.colors.skip.length ? { skip: s.colors.skip.slice() } : {},
                    s.colors.skipBy && typeof s.colors.skipBy === 'object' && !isArray(s.colors.skipBy) ? { skipBy: clone(s.colors.skipBy) } : {}))
  };
  var out = clone(s);
  if (out.smallHide !== undefined && !hideOK(out.smallHide, out.layout)) delete out.smallHide;   // out of step with the layout: worked out again
  Object.keys(known).forEach(function (k) {
    var v = known[k];
    // a group keeps its unknown members too (glance, colors, countdown are rebuilt above)
    out[k] = v && typeof v === 'object' && !isArray(v) && out[k] && typeof out[k] === 'object' && !isArray(out[k])
      ? merge(out[k], v) : v;
  });
  if (!s.countdown || !s.countdown.utc) delete out.countdown.utc;
  return out;
}
function merge(a, b) { var o = clone(a); Object.keys(b).forEach(function (k) { o[k] = b[k]; }); return o; }

// Standalone items for a row that needs one: the first the face does not show yet (or none).
var FREE_ITEMS = ['battery', 'status', 'date', 'day', 'month', 'week', 'year', 'dayNum', 'dayLong', 'monthLong',
                  'isoDate', 'fullDate', 'sun', 'hiLo', 'temperature', 'weatherIcon'];
function freeItem(used) { return FREE_ITEMS.filter(function (x) { return used.indexOf(x) < 0; })[0] || null; }

// The starting face on this watch: on the round one with room for 9 rows, the extra row at the
// bottom holds the battery (moved from its row), and a slot row in the short top row keeps only
// its first item (the day): both short rows show one item, centred.
function baseFor(w, m) {
  var o = clone(w), l = String(o.layout || '');
  if (!m.round || m.maxSlots < 9 || l.length !== 8 || count(l, 'H') >= 7) return o;
  o.slotRows = o.slotRows.map(function (r) { return r.length > 1 ? r.filter(function (x) { return x !== 'battery'; }) : r; });
  if (l[0] === 'H' && o.slotRows[0].length > 1) o.slotRows[0] = o.slotRows[0].slice(0, 1);
  // the battery, unless it is already alone in a row: then something the face does not show yet
  var used = [].concat.apply([], o.slotRows).concat(o.clockItem ? [o.clockItem] : []);
  var f = used.indexOf('battery') < 0 ? 'battery' : freeItem(used);
  if (!f) return o;
  o.slotRows.push([f]);
  o.layout = l + 'H';
  return o;
}

// The face as `m` (a MODELS entry) shows it, a copy in the working shape: a 9th row past the
// watch's room goes (the last row that is not the Main Clock, with what it holds), and heart rate
// items on a watch without the sensor take the first free item of NO_HR_ITEMS (or go).
// The rows a watch with fewer rows leaves out (the Pebble 2 Duo's 6): smallHide, one character per
// layout letter, '1' hidden there and kept in the face for larger watches. Until set, worked out:
// empty rows first, then time rows, place weather, the text and notification rows, weather here,
// the meeting, and slot rows last, each from the bottom; never the Main Clock.
var HIDE_ORDER = 'EZWXNLKH';
function hideOK(h, l) {
  if (typeof h !== 'string' || typeof l !== 'string' || h.length !== l.length || !/^[01]*$/.test(h)) return false;
  for (var i = 0; i < l.length; i++) if (h[i] === '1' && (l[i] === 'T' || l[i] === 'M')) return false;
  return true;
}
// from: the face's marks, kept: too few (a row added on another watch) get more in the order
// above, too many lose the ones that order would choose last.
function hideFor(l, slots, from) {
  var h = (from || l.replace(/./g, '0')).split(''), left = l.length - slots - count(h.join(''), '1');
  HIDE_ORDER.split('').forEach(function (c) {
    for (var i = l.length - 1; i >= 0 && left > 0; i--) if (l[i] === c && h[i] === '0') { h[i] = '1'; left--; }
  });
  HIDE_ORDER.split('').reverse().forEach(function (c) {
    for (var i = 0; i < l.length && left < 0; i++) if (l[i] === c && h[i] === '1') { h[i] = '0'; left++; }
  });
  return h.join('');
}
function forModel(w, m) {
  var o = clone(w), l = String(o.layout || '');
  // One row too many (a round face's 9th): the last row that is not the Main Clock goes. More
  // (the Duo's 6): empty rows first, then time rows, place weather, the text and notification
  // rows, weather here, the meeting, and slot rows last, each from the bottom.
  var drop = function (i) {
    var c = l[i], k = count(l.slice(0, i), c);
    if (c === 'Z') o.timeRows.splice(k, 1);
    if (c === 'W') o.weatherRows.splice(k, 1);
    if (c === 'H') o.slotRows.splice(k, 1);
    l = l.slice(0, i) + l.slice(i + 1);
  };
  if (m.maxSlots < SLOTS && l.length > m.maxSlots) {   // the Duo: the rows the face hides there (or the worked-out ones)
    var h = hideFor(l, m.maxSlots, hideOK(o.smallHide, l) ? o.smallHide : null);
    for (var j = l.length - 1; j >= 0; j--) if (h[j] === '1') drop(j);
  } else if (l.length === m.maxSlots + 1) {
    var i = l.length - 1;
    while (i >= 0 && (l[i] === 'T' || l[i] === 'M')) i--;
    drop(i);
  }
  delete o.smallHide;   // the watch's own rows from here on
  o.layout = l;
  // The big Main Clock is wider than the round watch's top and bottom rows: it swaps with its
  // neighbour (no row passes another of its kind, so each keeps its contents).
  if (m.round && o.layout.slice(0, 2) === 'TT') o.layout = o.layout[2] + 'TT' + o.layout.slice(3);
  if (m.round && o.layout.slice(-2) === 'TT') o.layout = o.layout.slice(0, -3) + 'TT' + o.layout[o.layout.length - 3];
  // Black and white: the background is black or white (the Light switch); the watch draws
  // everything else in the other one.
  if (m.color === false) o.colors = { bg: o.light ? 'white' : 'black', accent: 'red', mode: 'none' };
  if (!m.heartRate) {
    var used = [].concat.apply([], o.slotRows).concat(o.clockItem ? [o.clockItem] : []);
    var swap = function (x) {
      if (HR_ITEMS.indexOf(x) < 0) return x;
      var y = NO_HR_ITEMS.filter(function (n) { return used.indexOf(n) < 0; })[0];
      if (y) used.push(y);
      return y || null;
    };
    o.slotRows = o.slotRows.map(function (r) {   // an emptied row: something the face does not show yet
      var n = r.map(swap).filter(Boolean);
      if (n.length) return n;
      var f = freeItem(used);
      if (f) used.push(f);
      return f ? [f] : null;
    });
    // none left (every standalone item is on the face): the row's slot stays empty
    for (var k = o.slotRows.length - 1; k >= 0; k--) {
      if (o.slotRows[k]) continue;
      var at = -1;
      for (var j = 0, h = -1; j < o.layout.length; j++) if (o.layout[j] === 'H' && ++h === k) at = j;
      o.layout = o.layout.slice(0, at) + 'E' + o.layout.slice(at + 1);
      o.slotRows.splice(k, 1);
    }
    if (o.clockItem) o.clockItem = swap(o.clockItem) || '';
  }
  return o;
}

// ---- the stored face: rows of items -----------------------------------------------------
// { version: 1, rows: [{ items: [...] }], ...the other fields }. A row holds 0 to 3 items
// (left, middle, right); [] is an empty row. An item is a small item's name (ITEMS) or a
// full-width complication, an object alone in its row:
//   { type: 'clock', size: 'large' | 'small', mode, home, fixed }   (large fills 2 of the 8 rows)
//   { type: 'weatherHere' }   { type: 'meeting' }
//   { type: 'time', code, tz, city, weather, icon, happyClear }   { type: 'placeWeather', code, tz, city, happyClear }
// Beside other items (a row of 2 or 3) time, placeWeather and meeting are their compact forms:
// code + time, code + icon + temperature, the meeting's time.
// The phone works on the shape above (layout letters + main, timeRows, weatherRows, slotRows),
// which the page edits and the watch encoding reads; toRows / fromRows convert. Settings of a
// kind rather than of one row (weatherHere, weatherItems, badge, ...) stay at the top level.
// Complications that are once per face, whose compact form is an item of the same name.
var SINGLE_COMPACT = ['meeting', 'weatherHere', 'notifications', 'text'];
var WORK_KEYS = ['layout', 'main', 'timeRows', 'weatherRows', 'slotRows', 'zoneItems', 'placeItems'];
function without(o, keys) { var c = clone(o); keys.forEach(function (k) { delete c[k]; }); return c; }
// an object item: its own fields, then its type (a stray `type` field never wins)
function item(type, fields, extra) { var o = merge(without(fields || {}, ['type', 'size']), extra || {}); o.type = type; return o; }
function toRows(w) {
  var out = without(w, WORK_KEYS), rows = [], z = 0, ww = 0, h = 0, l = String(w.layout || '');
  for (var i = 0; i < l.length; i++) {
    var c = l[i];
    if (c === 'T') {
      if (i > 0 && l[i - 1] === 'T') continue;   // the large clock's second row
      rows.push({ items: [item('clock', w.main, { size: 'large' })] });
    } else if (c === 'M') rows.push({ items: [item('clock', w.main, { size: 'small' })] });
    else if (c === 'L') rows.push({ items: [item('weatherHere')] });
    else if (c === 'K') rows.push({ items: [item('meeting')] });
    else if (c === 'N') rows.push({ items: [item('notifications')] });
    else if (c === 'X') rows.push({ items: [item('text')] });
    else if (c === 'Z') rows.push({ items: [item('time', (w.timeRows || [])[z++])] });
    else if (c === 'W') rows.push({ items: [item('placeWeather', (w.weatherRows || [])[ww++])] });
    else if (c === 'H') {
      var srow = (w.slotRows || [])[h++] || [];
      rows.push({ items: srow.map(function (x) {   // compact forms as their complication
        var m = /^(zone|place)(\d)$/.exec(x);
        if (m) return item(m[1] === 'zone' ? 'time' : 'placeWeather', ((m[1] === 'zone' ? w.zoneItems : w.placeItems) || [])[+m[2] - 1]);
        // alone in a row the meeting's time and weather here stay items (as objects they would be the full rows)
        return SINGLE_COMPACT.indexOf(x) >= 0 && srow.length > 1 ? item(x) : x;
      }) });
    }
    else rows.push({ items: [] });
  }
  out.version = VERSION;
  out.rows = rows;
  return out;
}
// Rows -> the working shape. A row this version cannot place (an unknown type, a complication
// beside other items) becomes an empty row and is named in `dropped`.
function fromRows(f) {
  var w = without(f, ['rows']), letters = '', dropped = [];
  w.main = { mode: 'local', home: null, fixed: null };
  w.timeRows = []; w.weatherRows = []; w.slotRows = [];
  var zones = [], places = [];
  (isArray(f.rows) ? f.rows : []).forEach(function (r, i) {
    var it = r && typeof r === 'object' && isArray(r.items) ? r.items : null;
    if (!it || it.length > 3) { dropped.push('row ' + (i + 1)); letters += 'E'; return; }
    if (!it.length) { letters += 'E'; return; }
    if (it.every(function (x) { return typeof x === 'string'; })) { w.slotRows.push(it.slice()); letters += 'H'; return; }
    if (it.length > 1) {   // beside other items: the compact forms (a time row, place weather, the meeting's time)
      var row = [], bad = false, z2 = [], p2 = [];   // places taken only when the whole row is kept
      it.forEach(function (x) {
        if (typeof x === 'string') { row.push(x); return; }
        var t = x && typeof x === 'object' && !isArray(x) ? x.type : null;
        if (t === 'time' && zones.length + z2.length < MAX_ZONES) { z2.push(without(x, ['type'])); row.push('zone' + (zones.length + z2.length)); }
        else if (t === 'placeWeather' && places.length + p2.length < MAX_PLACES) { p2.push(without(x, ['type'])); row.push('place' + (places.length + p2.length)); }
        else if (SINGLE_COMPACT.indexOf(t) >= 0) row.push(t);
        else bad = true;
      });
      if (bad) { dropped.push('row ' + (i + 1)); letters += 'E'; return; }
      zones = zones.concat(z2); places = places.concat(p2);
      w.slotRows.push(row); letters += 'H'; return;
    }
    var x = it[0];
    if (it.length !== 1 || !x || typeof x !== 'object' || isArray(x)) { dropped.push('row ' + (i + 1)); letters += 'E'; return; }
    var rest = without(x, ['type']);
    if (x.type === 'clock') { w.main = without(rest, ['size']); letters += x.size === 'large' ? 'TT' : 'M'; }
    else if (x.type === 'weatherHere') letters += 'L';
    else if (x.type === 'meeting') letters += 'K';
    else if (x.type === 'notifications') letters += 'N';
    else if (x.type === 'text') letters += 'X';
    else if (x.type === 'time') {   // a full time row (a compact one left alone takes the row's defaults)
      if (rest.weather === undefined) rest.weather = !!rest.city;
      if (rest.icon === undefined) rest.icon = 'daynight';
      w.timeRows.push(rest); letters += 'Z';
    }
    else if (x.type === 'placeWeather') { w.weatherRows.push(rest); letters += 'W'; }
    else { dropped.push('row ' + (i + 1)); letters += 'E'; }
  });
  w.layout = letters;
  if (zones.length) w.zoneItems = zones;     // the rest come from the defaults (withDefaults)
  if (places.length) w.placeItems = places;
  return { face: w, dropped: dropped };
}

// ---- the settings document: presets -------------------------------------------------------
// One JSON document under DOC_KEY: { format, active, presets: [{ id, name, face }] }. A face is
// one preset's settings, stored as rows (above). Rules:
// - nothing is thrown away: a part of a face that fails its check takes the base's value
//   (`repaired` names it) and the stored document keeps the original until a save;
// - fields this version does not know are kept (normalize, and the envelope is copied);
// - a document from a newer format is read, never written (`readOnly`);
var FORMAT = 1;                         // the document's own format (see VERSION)
var DOC_KEY = 'tt_data';
var BACKUP_KEY = 'tt_data_backup';      // the raw document a save replaced after a repair
var OLD_KEYS = ['tt_doc', 'tt_settings', 'tt_backup', 'tt_settings_v3'];   // development builds before format 1: cleared
var MAX_PRESETS = 10;
var PRESET_NAME = /^[^\x00-\x1F\x7F]{1,24}$/;

function presetName(v) { return typeof v === 'string' && v.trim() === v && PRESET_NAME.test(v); }
function newID(presets) {
  var id;
  do { id = 'p' + Math.random().toString(36).slice(2, 8); }
  while (presets.some(function (p) { return p.id === id; }));
  return id;
}

// A face brought to the current version, every part that fails its check replaced by the
// base's: { face, repaired: [field names] | ['all'], newer }.
var LAYOUT_GROUP = ['layout', 'timeRows', 'weatherRows', 'slotRows'];   // checked together
function loadFace(raw, tzRules, icons, base) {
  var all = { face: normalize(clone(base)), repaired: ['all'], newer: false };
  try {
    if (!raw || typeof raw !== 'object' || isArray(raw)) return all;
    if (typeof raw.version === 'number' && raw.version > VERSION) return { face: null, repaired: [], newer: true };
    if (!isArray(raw.rows)) return all;
    var fr = fromRows(raw), s = withDefaults(fr.face);
    if (s.colors && typeof s.colors === 'object' && !isArray(s.colors)) {
      var mig = COLORS.migrate(s.colors), bg0 = s.colors.bg;
      s.colors = merge(s.colors, mig);   // unknown colour fields stay
      if (mig.skipBy) s.colors.skipBy = mig.skipBy; else delete s.colors.skipBy;   // only well-formed lists
      if (mig.bg !== bg0) delete s.colors.skip;   // a retired background's left-out colours go with it
    }
    // rows that could not be placed are reported, but replace nothing (they are empty rows now)
    var errs = validate(s, tzRules, icons), fix = [], note = fr.dropped.length ? ['layout'] : [];
    if (!errs.length) return { face: normalize(s), repaired: note, newer: false };
    errs.forEach(function (e) {
      var k = e.split(/[:. ]/)[0];
      if (k === 'time' || k === 'place' || LAYOUT_GROUP.indexOf(k) >= 0) k = 'layout';
      if (k !== 'layout' && !has(base, k)) k = 'all';
      if (fix.indexOf(k) < 0) fix.push(k);
    });
    if (fix.indexOf('all') >= 0) return all;
    var o = clone(s);
    fix.forEach(function (k) { (k === 'layout' ? LAYOUT_GROUP : [k]).forEach(function (f) { o[f] = clone(base[f]); }); });
    if (validate(o, tzRules, icons).length) return all;
    note.forEach(function (k) { if (fix.indexOf(k) < 0) fix.push(k); });
    return { face: normalize(o), repaired: fix, newer: false };
  } catch (e) { return all; }
}

// The document from storage: { doc, faces: { id: face }, repaired: { id: [...] }, readOnly,
// stored }. Version 3 settings (or none) become a document with one preset.
function loadDoc(storage, tzRules, icons, base, firstName) {
  var raw = null, doc = null, stored = false;
  try { raw = storage.getItem(DOC_KEY); } catch (e) { raw = null; }
  if (raw) { try { doc = JSON.parse(raw); } catch (e) { doc = null; } }
  if (!doc || typeof doc !== 'object' || isArray(doc)) doc = null;
  else stored = true;
  if (raw && !doc) { try { storage.setItem(BACKUP_KEY, raw); } catch (e) { /* keep going */ } }
  var readOnly = !!(doc && typeof doc.format === 'number' && doc.format > FORMAT);
  if (!doc) {   // nothing saved yet: one preset with the base
    var p = { id: newID([]), name: firstName || 'Preset 1', face: toRows(base) };
    doc = { format: FORMAT, active: p.id, presets: [p] };
    OLD_KEYS.forEach(function (k) { try { if (storage.getItem(k) !== null) storage.removeItem(k); } catch (e) { /* keep going */ } });
  }
  var out = clone(doc), faces = {}, repaired = {}, seen = {}, listRepaired = false;
  var given = isArray(doc.presets) ? doc.presets : [];
  out.presets = given.filter(function (p) {
    return p && typeof p === 'object' && !isArray(p) && typeof p.id === 'string' && /^[A-Za-z0-9_-]{1,16}$/.test(p.id) && !seen[p.id] && (seen[p.id] = true);
  }).slice(0, MAX_PRESETS).map(function (p, i) {
    var q = clone(p);
    if (!presetName(q.name)) { q.name = 'Preset ' + (i + 1); listRepaired = true; }
    var f = loadFace(q.face, tzRules, icons, base);
    if (f.newer) readOnly = true;
    faces[q.id] = f.face || normalize(clone(base));
    if (f.repaired.length) repaired[q.id] = f.repaired;
    if (!readOnly) q.face = faces[q.id];   // the stored copy stays as it was until a save
    return q;
  });
  if (out.presets.length !== given.length) listRepaired = true;   // a preset left out (bad id, a twin, past the limit)
  if (!out.presets.length) {
    var np = { id: newID([]), name: firstName || 'Preset 1', face: normalize(clone(base)) };
    out.presets.push(np); faces[np.id] = np.face;
  }
  if (!out.presets.some(function (p) { return p.id === out.active; })) out.active = out.presets[0].id;
  if (!readOnly) out.format = FORMAT;
  if (stored && !out.presets.some(function (p) { return p.id === doc.active; })) listRepaired = true;
  var state = { doc: out, faces: faces, repaired: repaired, readOnly: readOnly, stored: stored, raw: raw, listRepaired: listRepaired };
  return state;
}

// Store the document (and the active face under the older key). A repaired or upgraded
// document's previous raw text is kept once under BACKUP_KEY.
function saveDoc(storage, state) {
  if (state.readOnly) throw new Error('made by a newer version');
  var d = state.doc;
  d.format = FORMAT;
  d.presets.forEach(function (p) { p.face = toRows(state.faces[p.id]); });   // stored as rows
  if (state.raw && (Object.keys(state.repaired).length || state.listRepaired)) storage.setItem(BACKUP_KEY, state.raw);
  var text = JSON.stringify(d);
  storage.setItem(DOC_KEY, text);
  state.raw = text; state.stored = true; state.repaired = {}; state.listRepaired = false;
}
module.exports = {
  MODELS: MODELS, model: model, HR_ITEMS: HR_ITEMS, forModel: forModel, baseFor: baseFor, hideFor: hideFor, hideOK: hideOK,
  VERSION: VERSION, OPTION_DEFAULTS: OPTION_DEFAULTS, CHOICES: CHOICES,
  ITEMS: ITEMS, LABEL_KINDS: LABEL_KINDS, STATUS_ICONS: STATUS_ICONS, REFRESH: REFRESH, MEETING_LEADS: MEETING_LEADS, MAX_ROWS: MAX_ROWS, MAX_ZONES: MAX_ZONES, MAX_PLACES: MAX_PLACES, MAX_Z: MAX_Z, MAX_W: MAX_W, ICON_KINDS: ICON_KINDS, MAIN_MODES: MAIN_MODES,
  fitRows: fitRows, rowCount: rowCount, withDefaults: withDefaults, usedPlaces: usedPlaces,
  validate: validate, normalize: normalize, layoutOK: layoutOK,
  FORMAT: FORMAT, DOC_KEY: DOC_KEY, BACKUP_KEY: BACKUP_KEY, OLD_KEYS: OLD_KEYS, MAX_PRESETS: MAX_PRESETS,
  presetName: presetName, newID: newID, loadFace: loadFace, loadDoc: loadDoc, saveDoc: saveDoc,
  toRows: toRows, fromRows: fromRows
};
