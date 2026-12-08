// Kojipu Watch — PebbleKit JS companion (phone side)
//
// A thin, config-driven data layer. The watch shows generic rows (the Main Clock, time rows,
// place weather, badge); everything personal lives in CONFIG below: public defaults, or a
// preset.js, or what the settings page saved. The watch itself swaps a time row with home
// when it is in that row's time zone (it knows its own zone; this runtime does not).
//
// IMPORTANT: the Pebble JS runtime (emulator pypkjs and the watch) cannot do
// ICU timezones — Date.toLocaleString({timeZone}) / Intl.DateTimeFormat with a
// timeZone CRASHES the engine (V8 ICU OOM). Offsets come from explicit rules.

var ICONS = require('./icons');

// --- time-zone rules (ICU-free) ----------------------------------------------

// A DST switch: the n-th Sunday of a month (n = -1: the last), at an hour on a
// clock: 'utc', 'std' (local standard time) or 'dst' (local summer time).
// Every rule moves the clock by exactly one hour.
var DST_RULES = {
  EU: { start: { month: 2, n: -1, hour: 1, clock: 'utc' },    // last Sun Mar 01:00 UTC
        end:   { month: 9, n: -1, hour: 1, clock: 'utc' } },  // last Sun Oct 01:00 UTC
  US: { start: { month: 2, n: 2,  hour: 2, clock: 'std' },    // 2nd Sun Mar 02:00 local (US, Canada)
        end:   { month: 10, n: 1, hour: 2, clock: 'dst' } },  // 1st Sun Nov 02:00 local
  AU: { start: { month: 9, n: 1,  hour: 2, clock: 'std' },    // 1st Sun Oct 02:00 local (southern)
        end:   { month: 3, n: 1,  hour: 3, clock: 'dst' } },  // 1st Sun Apr 03:00 local
  NZ: { start: { month: 8, n: -1, hour: 2, clock: 'std' },    // last Sun Sep 02:00 local (southern)
        end:   { month: 3, n: 1,  hour: 3, clock: 'dst' } }   // 1st Sun Apr 03:00 local
};

// Day of month of the n-th (n = -1: last) Sunday of a month (month 0-based).
function nthSunday(year, month, n) {
  if (n < 0) {
    var last = new Date(Date.UTC(year, month + 1, 0));
    return last.getUTCDate() - last.getUTCDay();
  }
  var first = new Date(Date.UTC(year, month, 1)).getUTCDay();
  return 1 + ((7 - first) % 7) + (n - 1) * 7;
}

// UTC milliseconds of a switch in a given year for a zone with standard offset `std` (hours).
function switchTime(sw, year, std) {
  var shift = sw.clock === 'utc' ? 0 : sw.clock === 'std' ? std : std + 1;
  return Date.UTC(year, sw.month, nthSunday(year, sw.month, sw.n), sw.hour) - shift * 3600000;
}

function inDst(ruleID, std, now) {
  var r = DST_RULES[ruleID];
  if (!r) return false;
  var t = now.getTime(), y = now.getUTCFullYear();
  var start = switchTime(r.start, y, std), end = switchTime(r.end, y, std);
  // Northern rules run start..end inside one year; southern ones wrap the new year.
  return start < end ? (t >= start && t < end) : (t >= start || t < end);
}

// Time zones: standard UTC offset in hours (may be fractional) + DST rule (null: none).
// Keyed by IANA name so the settings page and the node test can use the real tz names.
var TZ_RULES = {
  'UTC':                 { std: 0,     dst: null },
  'Europe/London':       { std: 0,     dst: 'EU' },   // also Dublin, Lisbon
  'Europe/Prague':       { std: 1,     dst: 'EU' },   // Central Europe: Paris, Berlin, Rome, Madrid, ...
  'Europe/Athens':       { std: 2,     dst: 'EU' },   // Eastern Europe: Helsinki, Bucharest, Kyiv, ...
  'Africa/Johannesburg': { std: 2,     dst: null },
  'Europe/Istanbul':     { std: 3,     dst: null },
  'Europe/Moscow':       { std: 3,     dst: null },
  'Asia/Dubai':          { std: 4,     dst: null },
  'Asia/Karachi':        { std: 5,     dst: null },
  'Asia/Kolkata':        { std: 5.5,   dst: null },
  'Asia/Kathmandu':      { std: 5.75,  dst: null },
  'Asia/Dhaka':          { std: 6,     dst: null },
  'Asia/Bangkok':        { std: 7,     dst: null },   // also Hanoi, Ho Chi Minh City, Jakarta
  'Asia/Shanghai':       { std: 8,     dst: null },   // also Hong Kong, Taipei, Manila, Perth
  'Asia/Singapore':      { std: 8,     dst: null },   // also Kuala Lumpur
  'Asia/Tokyo':          { std: 9,     dst: null },
  'Asia/Seoul':          { std: 9,     dst: null },
  'Australia/Darwin':    { std: 9.5,   dst: null },
  'Australia/Adelaide':  { std: 9.5,   dst: 'AU' },
  'Australia/Brisbane':  { std: 10,    dst: null },
  'Australia/Sydney':    { std: 10,    dst: 'AU' },   // also Melbourne, Canberra, Hobart
  'Pacific/Auckland':    { std: 12,    dst: 'NZ' },
  'Pacific/Honolulu':    { std: -10,   dst: null },
  'America/Anchorage':   { std: -9,    dst: 'US' },
  'America/Los_Angeles': { std: -8,    dst: 'US' },
  'America/Denver':      { std: -7,    dst: 'US' },
  'America/Phoenix':     { std: -7,    dst: null },
  'America/Chicago':     { std: -6,    dst: 'US' },
  'America/Mexico_City': { std: -6,    dst: null },
  'America/New_York':    { std: -5,    dst: 'US' },   // also Toronto
  'America/Halifax':     { std: -4,    dst: 'US' },
  'America/St_Johns':    { std: -3.5,  dst: 'US' },
  'America/Sao_Paulo':   { std: -3,    dst: null },
  'America/Argentina/Buenos_Aires': { std: -3, dst: null }
};

// Zones that keep the same rules as one in the table (so the offset is known offline); the
// name stays the real one, which the watch compares with its own for the swap.
var TZ_ALIAS = {
  'Asia/Hong_Kong': 'Asia/Shanghai', 'Asia/Taipei': 'Asia/Shanghai', 'Asia/Manila': 'Asia/Shanghai',
  'Australia/Perth': 'Asia/Shanghai', 'Asia/Kuala_Lumpur': 'Asia/Singapore',
  'Asia/Ho_Chi_Minh': 'Asia/Bangkok', 'Asia/Jakarta': 'Asia/Bangkok',
  'Europe/Helsinki': 'Europe/Athens', 'Europe/Berlin': 'Europe/Prague', 'Europe/Paris': 'Europe/Prague',
  'Europe/Rome': 'Europe/Prague', 'Europe/Madrid': 'Europe/Prague', 'Europe/Amsterdam': 'Europe/Prague',
  'Europe/Vienna': 'Europe/Prague', 'Europe/Zurich': 'Europe/Prague', 'Europe/Dublin': 'Europe/London',
  'Europe/Lisbon': 'Europe/London', 'America/Toronto': 'America/New_York', 'Australia/Melbourne': 'Australia/Sydney'
};
// Every zone the phone can work out by itself: the table plus the aliases.
var TZ_KNOWN = Object.create(null);   // no inherited names ('constructor' is not a zone)
Object.keys(TZ_RULES).concat(Object.keys(TZ_ALIAS)).forEach(function (z) { TZ_KNOWN[z] = true; });

// UTC offset in seconds of a time zone at a moment.
function tzOffset(zone, now) {
  var own = Object.prototype.hasOwnProperty;
  var z = TZ_RULES[own.call(TZ_ALIAS, zone) ? TZ_ALIAS[zone] : zone];
  if (!own.call(TZ_RULES, own.call(TZ_ALIAS, zone) ? TZ_ALIAS[zone] : zone)) return 0;   // callers check TZ_KNOWN first
  return Math.round((z.std + (inDst(z.dst, z.std, now) ? 1 : 0)) * 3600);
}

// --- CONFIG -----------------------------------------------------------------

// Public defaults, in the stored form (settings.js: rows of items). An optional
// preset.js replaces them as a whole (a personal setup; what the settings page saves replaces
// both until it is reset). A place is { code, tz, city: { name, lat, lon } | null }: the city
// gives the row its weather (and the offset of a zone missing from TZ_RULES).
// The Main Clock's mode: 'local' (the phone's zone), 'home' (local, and a time row in the
// watch's zone swaps with `home`), or 'fixed' (always `fixed`'s zone).
var DEFAULTS = {
  version: 1,
  rows: [
    { items: ['day', 'badge', 'date'] },
    { items: [{ type: 'clock', size: 'large', mode: 'local', home: null, fixed: null }] },
    { items: [{ type: 'weatherHere' }] },
    { items: [{ type: 'time', code: 'TYO', tz: 'Asia/Tokyo', city: { name: 'Tokyo', lat: 35.6762, lon: 139.6503 }, weather: true, icon: 'daynight' }] },
    { items: [{ type: 'time', code: 'NYC', tz: 'America/New_York', city: { name: 'New York', lat: 40.7128, lon: -74.0060 }, weather: true, icon: 'daynight' }] },
    { items: [{ type: 'meeting' }] },
    { items: ['heartRate', 'status', 'battery'] }
  ],
  badge: { icon: '', text: '' }
};

// The base is the public defaults or the preset; settings saved from the settings page
// replace it as a whole until they are reset.
var SETTINGS = require('./settings');
var COLORS = require('./colors');
// The phone works on the editor's shape; missing options take OPTION_DEFAULTS.
function fromStored(f) { return SETTINGS.withDefaults(SETTINGS.fromRows(f).face); }
DEFAULTS = fromStored(DEFAULTS);

var BASE = DEFAULTS;
try {
  BASE = fromStored(require('./preset'));
  BASE.colors = COLORS.migrate(BASE.colors);   // a preset written for an older palette
  if (COLORS.validate(BASE.colors).length) BASE.colors = DEFAULTS.colors;
} catch (e) { BASE = DEFAULTS; }

// Badge icons: the small 7x7 set (the big set is battery and status glyphs).
var BADGE_ICONS = {};
Object.keys(ICONS).forEach(function (k) { if (ICONS[k] < '\uE100') BADGE_ICONS[k] = ICONS[k]; });

var STORE = typeof localStorage !== 'undefined' ? localStorage : null;
// The settings document: presets, one active. CONFIG is the active preset's face.
var DOC = SETTINGS.loadDoc(STORE || { getItem: function () { return null; }, setItem: function () {} }, TZ_KNOWN, BADGE_ICONS, BASE);
// The watch model (its platform: the Round 2 has room for a 9th row and, like the Pebble 2 Duo,
// no heart rate sensor); unknown until the watch connects, the Time 2 until then.
function watchModel() {
  try { return SETTINGS.model(Pebble.getActiveWatchInfo().platform); } catch (e) { return SETTINGS.model(''); }
}
// FACE is the active preset's face as saved; CONFIG is it as this watch shows it (everything
// sent to the watch reads CONFIG, the settings page FACE).
var FACE = DOC.faces[DOC.doc.active] || BASE;
var CONFIG = SETTINGS.forModel(FACE, watchModel());

// --- where the watch is -------------------------------------------------------

// The watch's own time zone name (it sends it: this runtime cannot read zones), kept so the
// weather row can fall back to the matching place's city without a location fix.
var WATCH_TZ = '';
try { WATCH_TZ = localStorage.getItem('tt_watch_tz') || ''; } catch (e) { /* no storage */ }

// --- units and options ---------------------------------------------------------

// What the phone says (Core app's built-in preferences/units source); null until it does,
// or for ever on a phone app without it. The clock comes from the watch's own setting.
var PHONE = { temp: null, locale: null };

function locale() {
  return PHONE.locale || (typeof navigator !== 'undefined' && navigator.language) || '';
}
// Countries that use °F; languages and regions that write the month first.
var F_REGIONS = ['US', 'LR', 'MM', 'BS', 'BZ', 'KY', 'PW', 'FM', 'MH'];
var MD_LANGS = ['ja', 'zh', 'ko'], MD_REGIONS = ['US', 'PH'];
function region(loc) { var m = /[-_]([A-Za-z]{2})\b/.exec(loc); return m ? m[1].toUpperCase() : ''; }

// What "auto" means on this phone.
function phoneFahrenheit() {
  if (PHONE.temp) return PHONE.temp.indexOf('F') >= 0;
  return F_REGIONS.indexOf(region(locale())) >= 0;
}
function phoneMonthFirst() {
  var loc = locale();
  if (!loc) return true;                                  // nothing known: MM/DD
  try {                                                   // the locale's own numeric month/day order
    var parts = new Intl.DateTimeFormat(loc, { month: 'numeric', day: 'numeric' }).formatToParts(new Date(2026, 10, 29));
    var types = parts.map(function (x) { return x.type; });
    if (types.indexOf('month') >= 0 && types.indexOf('day') >= 0) return types.indexOf('month') < types.indexOf('day');
  } catch (e) { /* no Intl on this phone: the lists below */ }
  return MD_LANGS.indexOf(loc.slice(0, 2).toLowerCase()) >= 0 || MD_REGIONS.indexOf(region(loc)) >= 0;
}
function useFahrenheit() { var t = CONFIG.units.temp; return t === 'auto' ? phoneFahrenheit() : t === 'F'; }
function monthFirst() { var d = CONFIG.units.date; return d === 'auto' ? phoneMonthFirst() : d === 'MD'; }

// Bumped on every unit change: a weather reply asked for under an older unit is dropped,
// even when the unit has since switched back (°F -> °C -> °F).
var unitGen = 0;

// The watch's OPTIONS bits (see main.c); 0 is the original face.
function optionsBits() {
  var b = { auto: 0, '24': 1, '12': 2 }[CONFIG.units.clock];
  if (useFahrenheit()) b |= 0x004;
  if (monthFirst()) b |= 0x008;
  b |= ({ glance: 0, off: 1, always: 2 }[CONFIG.seconds]) << 4;
  var g = CONFIG.glance;
  if (!g.on) b |= 0x40000;
  if (CONFIG.dndIcon) b |= 0x040;
  if (CONFIG.clockStatus) b |= 0x80000000;   // the sign bit: sent as a negative int32
  if (!g.buzz) b |= 0x080;
  if (!g.scroll) b |= 0x2000;
  // The live battery level and heart rate show in their slot items: with no row showing
  // one, its Glance timer has nothing to update.
  var shown = slotItems();
  if (!g.battery || shown.indexOf('battery') < 0) b |= 0x4000;
  if (!g.heartRate || shown.indexOf('heartRate') < 0) b |= 0x8000;
  if (!CONFIG.calendarBuzz) b |= 0x100;
  if (CONFIG.cityRows === 'ampm') b |= 0x200;
  if (CONFIG.timeAlign === 'center') b |= 0x400;
  if (CONFIG.battery === 'number') b |= 0x800;
  if (!CONFIG.leadingZero) b |= 0x1000;
  if (CONFIG.colonAccent) b |= 0x200000;   // the times' colon in the accent
  if (CONFIG.colonBlink) b |= 0x400000;    // every colon blinks with the seconds
  // items show their icon; these kinds show their letters instead (HR, ST, RN, SR / SS)
  var tl = CONFIG.textLabels || [], LBITS = { heartRate: 0x800000, steps: 0x1000000, rain: 0x2000000, sun: 0x4000000 };
  tl.forEach(function (k) { if (LBITS[k]) b |= LBITS[k]; });
  if (CONFIG.notifCount === false) b |= 0x8000000;   // notifications row without the count
  var SBITS = { bluetooth: 0x10000000, dnd: 0x20000000, charging: 0x40000000 };   // status icons switched off
  (CONFIG.statusHide || []).forEach(function (k) { if (SBITS[k]) b |= SBITS[k]; });
  if (CONFIG.weatherHere && CONFIG.weatherHere.happyClear) b |= 0x80000;     // weather row: happy face when clear
  if (CONFIG.weatherItems && CONFIG.weatherItems.happyClear) b |= 0x100000;  // weather slot items: the same
  return b;
}
function unitParam() { return useFahrenheit() ? '&temperature_unit=fahrenheit' : ''; }

// Reads one text property of the units envelope ({ instances: [{ properties: { temperature:
// { shortText: { text } } } }] }); null when it is not there.
function unitText(env, prop) {
  try {
    var p = env.instances[0].properties[prop];
    var v = p.shortText || p.short_text;
    return typeof v === 'string' ? v : v.text;
  } catch (e) { return null; }
}

// Every message wakes the watch's radio, so one the watch already has is not sent again: each
// key remembers the value the watch last confirmed. Unchanged values still go once an hour,
// which also keeps the watch's weather fresh (it drops weather older than 3 hours).
var delivered = {}, RESEND_MS = 3600000, startedAt = 0, sendSeq = 0;
function forgetDelivered() { delivered = {}; }   // the watch may have lost what it had: send all again
function sendDict(dict, failed, done) {
  var keys = Object.keys(dict), vals = {}, now = Date.now(), seq = ++sendSeq;
  keys.forEach(function (k) { vals[k] = JSON.stringify(dict[k]); });
  if (keys.length && keys.every(function (k) { var d = delivered[k]; return d && d.v === vals[k] && now - d.at < RESEND_MS; })) { if (done) done(); return; }   // the watch has it already
  // Logs name the keys only: titles (meetings, notifications) and the text stay out of the logs.
  Pebble.sendAppMessage(dict,
    function () {
      var at = Date.now();
      keys.forEach(function (k) { if (!delivered[k] || delivered[k].seq < seq) delivered[k] = { v: vals[k], at: at, seq: seq }; });
      console.log('TT: sent ' + keys.join(','));
      if (done) done();
    },
    function (e) {
      // unknown on the watch now (it may have arrived unconfirmed): the next one goes, unless a
      // later message already confirmed that key
      keys.forEach(function (k) { if (!delivered[k] || delivered[k].seq < seq) delete delivered[k]; });
      console.log('TT: send failed ' + keys.join(',')); if (failed) failed(e);
    });
}

// --- time rows and place weather ------------------------------------------------

var NO_TEMP = -1000, OFF_UNKNOWN = -0x7fffffff;
var MAIN_MODE = { local: 0, home: 1, fixed: 2 };

// FNV-1a of a zone name, as the watch hashes its own (fnv1a in main.c).
function fnv1a(str) {
  var h = 2166136261;
  for (var i = 0; i < str.length; i++) { h ^= str.charCodeAt(i) & 0xff; h = Math.imul(h, 16777619) >>> 0; }
  return h >>> 0;
}

// Weather and offsets by place, from the last batch fetch: key "lat,lon" -> { temp, day, code,
// off }; zone offsets learned from replies (for zones TZ_RULES does not know), kept across restarts.
var WX = {};
var WX_MAX_AGE = 3 * 3600000;   // older weather is left out (the watch shows --)
function wxOf(city) { var w = WX[placeKey(city)]; return w && Date.now() - w.at < WX_MAX_AGE ? w : null; }
var placesGen = 0;   // only the newest places request may write its reply
var TZ_OFF = {};
try { TZ_OFF = JSON.parse(localStorage.getItem('tt_tz_off') || '{}') || {}; } catch (e) { TZ_OFF = {}; }
function placeKey(c) { return c.lat.toFixed(4) + ',' + c.lon.toFixed(4); }

// A place's UTC offset now (s): the rules, else the last offset a weather reply gave for
// its city (refreshed with each fetch, so a daylight-saving change heals on the next sync).
function offsetOf(p, now) {
  if (!p) return OFF_UNKNOWN;
  if (TZ_KNOWN[p.tz]) return tzOffset(p.tz, now);
  var w = p.city && WX[placeKey(p.city)];
  if (w && typeof w.off === 'number' && w.tz === p.tz) return w.off;   // the reply's offset is its point's zone: only if that is this zone
  return typeof TZ_OFF[p.tz] === 'number' ? TZ_OFF[p.tz] : OFF_UNKNOWN;
}

function icyRain(code) { return code === 56 || code === 57 || code === 66 || code === 67; }   // freezing drizzle, freezing rain
// Open-Meteo weather code + is_day -> the watch's icon index (WX_ICONS in main.c).
function weatherIcon(code, day) {
  if (icyRain(code)) return 11;
  if (code <= 1) return day ? 1 : 2;                        // clear, mainly clear: sun / moon
  if (code === 2) return day ? 4 : 5;                       // part cloud (day / night)
  if (code === 3) return 3;                                 // cloud
  if (code <= 48) return 9;                                 // fog
  if ((code >= 71 && code <= 77) || code === 85 || code === 86) return 7;   // snow
  if (code >= 95) return 8;                                 // thunder
  return 6;                                                 // drizzle, rain, showers
}
// A clear day (the sun, 1) as the happy face (10) where the row asks for it.
function happy(icon, r) { return icon === 1 && r.happyClear ? 10 : icon; }
// A time row's icon: day/night (the city's real one, else by the hour on the watch: 255),
// the weather icon, or none.
function rowIcon(r) {
  var w = r.city && wxOf(r.city);
  if (r.icon === 'none') return 0;
  if (r.icon === 'dayOffset') return 254;   // the watch shows +1 / -1 there instead
  if (r.icon === 'weather') return w ? happy(weatherIcon(w.code, w.day), r) : 0;
  return w ? (w.day ? 1 : 2) : 255;
}
function rowTemp(r) {
  var w = r.weather && r.icon !== 'dayOffset' && r.city && wxOf(r.city);
  return w ? w.temp : NO_TEMP;
}

function push32(b, v) { v = v | 0; b.push(v & 255, (v >>> 8) & 255, (v >>> 16) & 255, (v >>> 24) & 255); }
function push16(b, v) { v = v | 0; b.push(v & 255, (v >>> 8) & 255); }
function pushCode(b, code) { for (var i = 0; i < 3; i++) b.push(i < code.length ? code.charCodeAt(i) : 0); }
function pushRow(b, r, now) {
  pushCode(b, r.code);
  push32(b, fnv1a(r.tz));
  push32(b, offsetOf(r, now));
  push16(b, rowTemp(r));
  b.push(rowIcon(r));
}

// ZROWS: [1, main mode, main offset, has home, n, home row?, rows] (zrows_parse in main.c).
function zrowsBytes() {
  var now = new Date(), m = CONFIG.main, home = m.mode === 'home' && m.home;
  var b = [1, MAIN_MODE[m.mode]];
  push32(b, m.mode === 'fixed' ? offsetOf(m.fixed, now) : 0);
  b.push(home ? 1 : 0, CONFIG.timeRows.length);
  if (home) pushRow(b, { code: m.home.code, tz: m.home.tz, city: m.home.city, weather: true, icon: 'daynight' }, now);
  CONFIG.timeRows.forEach(function (r) { pushRow(b, r, now); });
  return b;
}
// WROWS: [n, rows: code, icon, temperature, condition (12, zero-padded)].
// The compact place weather on the face, in number order (WROWS after the full-width rows).
function compactPlaces() { return SETTINGS.usedPlaces(CONFIG.slotRows).map(function (x) { return CONFIG.placeItems[+x.charAt(5) - 1]; }); }
// The full-width place weather rows first, then the compact ones on the face.
function wrowsBytes() {
  var all = CONFIG.weatherRows.concat(compactPlaces()), b = [all.length];
  all.forEach(function (r) {
    var w = wxOf(r.city);
    pushCode(b, r.code);
    b.push(w ? happy(weatherIcon(w.code, w.day), r) : 0);
    push16(b, w ? w.temp : NO_TEMP);
    var t = w ? conditionText(w.code) : '';
    for (var i = 0; i < 12; i++) b.push(i < t.length ? t.charCodeAt(i) & 0x7f : 0);
  });
  return b;
}

// Everything the face shows apart from the weather row and the calendar.
function faceDict() {
  return {
    BADGE_ICON: ICONS[CONFIG.badge.icon] || '',
    BADGE_TEXT: CONFIG.badge.text,
    LAYOUT: CONFIG.layout,
    ROWS: rowsBytes(),
    CLOCK_ITEM: SETTINGS.ITEMS.indexOf(clockItem()) + 1,   // 0: none
    ZROWS: zrowsBytes(),
    WROWS: wrowsBytes(),
    OPTIONS: optionsBits(),
    GLANCE_LEN: CONFIG.glance.minutes * 60,   // seconds
    COLORS: COLORS.watchBytes(CONFIG.colors),
    SZONES: szonesBytes(),
    COUNTDOWN: CONFIG.countdown.utc || 0,
    COUNT_LABEL: CONFIG.countdown.label,
    STEPS_GOAL: CONFIG.stepsGoal,
    LOW_POWER: CONFIG.lowPower,   // % (0 off)
    HEALTH_EVERY: (CONFIG.refresh && CONFIG.refresh.health) || 0,   // seconds; 0 auto
    TEXT: CONFIG.text || '',
    MEET_LEAD: typeof CONFIG.meetingLead === 'number' ? CONFIG.meetingLead : 15,   // minutes
    HR_PERIOD: (shown('heartRate') || shown('heartRateRange') ? ((CONFIG.refresh && CONFIG.refresh.heartRate) || 0) * 60 : 0)   // seconds; 0 the watch's own (and with no heart rate on the face)
  };
}
// The compact time zones: [2, then per zone code (3 bytes) and UTC offset (i32 LE)].
// SZONES: the compact time zones up to the highest one on the face (zone1-6).
function usedUpTo(prefix) {
  var n = 0;
  [].concat.apply([], CONFIG.slotRows || []).forEach(function (x) { var m = new RegExp('^' + prefix + '(\\d)$').exec(x); if (m) n = Math.max(n, +m[1]); });
  return n;
}
function szonesBytes(now) {
  var zs = CONFIG.zoneItems.slice(0, usedUpTo('zone')), b = [zs.length];
  zs.forEach(function (p) {
    var code = (p.code + '   ').slice(0, 3), off = offsetOf(p, now || new Date());
    for (var i = 0; i < 3; i++) b.push(code.charCodeAt(i));
    b.push(off & 255, (off >> 8) & 255, (off >> 16) & 255, (off >>> 24) & 255);
  });
  return b;
}
// The countdown target: 'YYYY-MM-DDTHH:MM' in the phone's time, as epoch seconds (0 none).
function countdownAt(at) {
  var m = /^(\d{4})-(\d\d)-(\d\d)T(\d\d):(\d\d)$/.exec(at || '');
  var t = m ? Math.floor(new Date(+m[1], +m[2] - 1, +m[3], +m[4], +m[5]).getTime() / 1000) : 0;
  return t > 0 && t < 0x7fffffff ? t : 0;   // the watch keeps it in 32 bits
}
function sendZones(done) { sendDict(faceDict(), null, done); }
// The face with its places' weather is on the watch (sent now, or already there): the store and
// golden runners wait for this line after a save.
function placesIn() { console.log('TT: places weather on the watch'); }

// Every place with a city: the time rows, home, the fixed zone and the place weather.
function places() {
  var m = CONFIG.main, out = CONFIG.timeRows.concat(CONFIG.weatherRows);
  // compact time zones and place weather: only those on the face
  CONFIG.zoneItems.forEach(function (p, k) { if (shown('zone' + (k + 1))) out.push(p); });
  out = out.concat(compactPlaces());
  if (m.mode === 'home' && m.home) out.push(m.home);
  if (m.mode === 'fixed' && m.fixed) out.push(m.fixed);
  return out.filter(function (p) { return p && p.city; });
}

// One Open-Meteo request for all of them (current weather, day/night and each place's own
// offset). A reply asked under another unit or for other places is dropped.
function fetchPlaces() {
  Object.keys(WX).forEach(function (k) { if (Date.now() - WX[k].at >= WX_MAX_AGE) delete WX[k]; });   // too old to show, or a place gone
  var ps = places();
  if (!ps.length) { sendZones(placesIn); return; }
  var keys = [], lats = [], lons = [];
  ps.forEach(function (p) {
    var k = placeKey(p.city);
    if (keys.indexOf(k) >= 0) return;
    keys.push(k); lats.push(p.city.lat.toFixed(4)); lons.push(p.city.lon.toFixed(4));
  });
  var url = 'https://api.open-meteo.com/v1/forecast?latitude=' + lats.join(',') + '&longitude=' + lons.join(',') +
    '&current=temperature_2m,is_day,weather_code&timezone=auto' + unitParam();
  var gen = unitGen, sig = keys.join(';'), mine = ++placesGen;
  var xhr = new XMLHttpRequest();
  xhr.open('GET', url, true);
  xhr.onload = function () {
    if (gen !== unitGen || mine !== placesGen) return;   // another unit, or a newer request is out
    if (xhr.status !== 200) { console.log('TT: places weather request failed (HTTP ' + xhr.status + ')'); sendZones(); return; }
    try {
      var d = JSON.parse(xhr.responseText), list = Object.prototype.toString.call(d) === '[object Array]' ? d : [d];
      list.forEach(function (x, i) {
        if (!x || !x.current || i >= keys.length) return;
        WX[keys[i]] = { temp: Math.round(x.current.temperature_2m), day: !!x.current.is_day,
                        code: x.current.weather_code, at: Date.now(), off: x.utc_offset_seconds, tz: x.timezone };
      });
      ps.forEach(function (p) { var w = WX[placeKey(p.city)]; if (w && typeof w.off === 'number' && w.tz === p.tz) TZ_OFF[p.tz] = w.off; });
      try { localStorage.setItem('tt_tz_off', JSON.stringify(TZ_OFF)); } catch (e) { /* ignore */ }
      var missing = keys.filter(function (k) { return !WX[k]; }).length;   // a reply short of a place
      if (missing) console.log('TT: places weather parse error: ' + missing + ' missing');
      if (sig === places().map(function (p) { return placeKey(p.city); }).filter(function (k, i, a) { return a.indexOf(k) === i; }).join(';')) sendZones(missing ? null : placesIn);
    } catch (e) { console.log('TT: places weather parse error ' + e); }
  };
  xhr.onerror = function () { console.log('TT: places weather request failed'); sendZones(); };
  xhr.send();
}

// The watch's ROWS bytes: row count, then each row's left, middle, right ids (1-based, 0
// empty): one slot is [a, 0, 0], two are [a, 0, b], three [a, b, c].
function rowsBytes() {
  var rows = CONFIG.slotRows;
  if (!rows.length) return [1, 1, 7, 6];   // no slot row on the face: keep the default
  var b = [rows.length];
  rows.forEach(function (r) {
    // compact place weather: its WROWS row (after the full-width ones, in number order), its id counts on from place1
    var id = r.map(function (x) {
      var k = SETTINGS.usedPlaces(CONFIG.slotRows).indexOf(x);
      return k >= 0 ? SETTINGS.ITEMS.indexOf('place1') + 1 + CONFIG.weatherRows.length + k : SETTINGS.ITEMS.indexOf(x) + 1;
    });
    b.push.apply(b, r.length === 1 ? [id[0], 0, 0] : r.length === 2 ? [id[0], 0, id[1]] : id);
  });
  return b;
}

// Open-Meteo WMO weather code -> short condition text.
function conditionText(code) {
  if (icyRain(code)) return 'Icy rain';
  if (code <= 1) return 'Clear';      // clear, mainly clear
  if (code === 2) return 'Cloudy';    // partly cloudy: the icon shows the sun or moon behind a cloud
  if (code === 3) return 'Overcast';
  if (code <= 48) return 'Fog';
  if (code <= 57) return 'Drizzle';
  if (code <= 67) return 'Rain';
  if (code <= 77) return 'Snow';
  if (code <= 82) return 'Showers';
  if (code <= 86) return 'Snow';
  return 'Storm';
}

// The weather row: where the phone is. Without a location fix, the place (time row, home
// or fixed zone) in the watch's own time zone stands in, if it has a city.
var localGen = 0;   // only the newest weather-here lookup (or a clear) counts
function sendLocalWeather(lat, lon, mine) {
  var url = 'https://api.open-meteo.com/v1/forecast?latitude=' + lat + '&longitude=' + lon +
    '&current=temperature_2m,weather_code,is_day&daily=sunrise,sunset,temperature_2m_max,temperature_2m_min' +
    '&hourly=precipitation_probability,precipitation&forecast_days=2&timezone=auto&timeformat=unixtime' + unitParam();
  var gen = unitGen;
  var xhr = new XMLHttpRequest();
  xhr.open('GET', url, true);
  xhr.onload = function () {
    try {
      var data = JSON.parse(xhr.responseText);
      if (gen !== unitGen || mine !== localGen) return;   // another unit, or a newer request (or a clear) since
      var rain = rainWarning(data);
      sendDict({
        RAIN_AT: rain.at, RAIN_ID: rain.id,
        OPTIONS: optionsBits(),
        TEMPERATURE: Math.round(data.current.temperature_2m),
        CONDITIONS: conditionText(data.current.weather_code),
        WX_ICON: weatherIcon(data.current.weather_code, !!data.current.is_day),
        WX_EXTRA: wxExtraBytes(data)
      });
    } catch (e) { console.log('TT: weather parse error ' + e); }
  };
  xhr.onerror = function () { console.log('TT: weather request failed'); };
  xhr.send();
  if (shown('aqi')) sendAirQuality(lat, lon, mine);
}
// The items on the face: the slot rows', and the one beside the small Main Clock.
function clockItem() { return CONFIG.clockItem && CONFIG.layout.indexOf('M') >= 0 ? CONFIG.clockItem : ''; }
function slotItems() { return [].concat.apply([], CONFIG.slotRows || []).concat(clockItem() || []); }
function shown(item) { return slotItems().indexOf(item) >= 0; }

// The day where the phone is (timeformat=unixtime, so sunrise and sunset are true instants
// even across a clock change): WX_EXTRA bytes [3, sunrise, sunset, tomorrow's sunrise and
// sunset (i32 epoch s, 0 unknown), day 0 (u16 local days since 1970), high and low for day
// 0 and day 1 (i16), the highest rain chance in the coming 3 hours (u8, 255 unknown) and the
// end of those hours (i32)]. The watch takes the high and low of the day that is its date.
function wxExtraBytes(d) {
  function i32(v) { v = typeof v === 'number' ? v : 0; return [v & 255, (v >> 8) & 255, (v >> 16) & 255, (v >>> 24) & 255]; }
  function u16(v) { return [v & 255, (v >> 8) & 255]; }
  function i16(v) { v = typeof v === 'number' ? Math.round(v) : NO_TEMP; return [v & 255, (v >> 8) & 255]; }
  var day = d.daily || {}, dates = day.time || [], sr = day.sunrise || [], ss = day.sunset || [];
  var hi = day.temperature_2m_max || [], lo = day.temperature_2m_min || [];
  if (typeof dates[0] !== 'number') return wxExtraUnknown();
  var d0 = Math.round((dates[0] + (d.utc_offset_seconds || 0)) / 86400);   // local midnight -> its day number
  // Polar day or night: Open-Meteo gives the day's boundaries, not a sunrise or sunset.
  function real(k, v) { return typeof v === 'number' && sr[k] !== ss[k] && v !== dates[k] && v !== dates[k] + 86400 ? v : 0; }
  var b = [3].concat(i32(real(0, sr[0])), i32(real(0, ss[0])), i32(real(1, sr[1])), i32(real(1, ss[1])),
                     u16(d0), i16(hi[0]), i16(lo[0]), i16(hi[1]), i16(lo[1]));
  // Each hourly chance covers the hour before its time: the coming 3 hours are the first
  // 3 entries after now (the one ending next is the hour now under way).
  var h = d.hourly || {}, times = h.time || [], p = h.precipitation_probability || [], now = (d.current || {}).time || 0;
  var rain = 255, first = -1, until = 0;
  for (var i = 0; i < times.length && first < 0; i++) if (times[i] > now) first = i;
  for (var j = first; first >= 0 && j < first + 3 && j < p.length; j++) {
    if (typeof p[j] === 'number') rain = rain === 255 ? p[j] : Math.max(rain, p[j]);
    until = times[j];
  }
  return b.concat([rain], i32(until));
}
// The weather row's rain warning: `at`, the start of the first of the coming 3 hours with a high
// enough chance of at least 0.2 mm (0: none, or it is raining or snowing already: the row says so),
// and `id`, the same for one warning's whole life, so the watch buzzes once (0: no buzz).
// A warning stays until its chance is 10 % below the level it started at. One that comes back
// within 3 hours (or after the rain it warned of) is the same warning.
function rainWarning(d) {
  var now = (d.current || {}).time || 0, wet = (d.current || {}).weather_code >= 51, was = {}, at = 0;
  try { was = JSON.parse(localStorage.getItem('tt_rain') || '{}') || {}; } catch (e) { was = {}; }
  var same = was.id > 0 && now - was.last < 3 * 3600 &&
    !(Math.abs(was.lat - d.latitude) > 0.5 || Math.abs(was.lon - d.longitude) > 0.5);   // another place: another warning
  var h = d.hourly || {}, times = h.time || [], p = h.precipitation_probability || [], mm = h.precipitation || [];
  var need = CONFIG.rainWarn - (same && was.on ? 10 : 0);
  if (CONFIG.rainWarn && CONFIG.layout.indexOf('L') >= 0 && !wet) {
    for (var i = 0, n = 0; i < times.length && n < 3 && !at; i++) {
      if (times[i] <= now) continue;   // each entry covers the hour before its time
      n++;
      if (p[i] >= need && mm[i] >= 0.2) at = times[i] - 3600;
    }
  }
  var next = { id: at && !same ? now : was.id || 0, last: at || (wet && same) ? now : was.last || 0, on: !!at, lat: d.latitude, lon: d.longitude };
  try { localStorage.setItem('tt_rain', JSON.stringify(next)); } catch (e) { /* ignore */ }
  return { at: at, id: at && CONFIG.rainBuzz ? next.id : 0 };
}
function wxExtraUnknown() {
  return [3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0].concat(
    [NO_TEMP & 255, (NO_TEMP >> 8) & 255, NO_TEMP & 255, (NO_TEMP >> 8) & 255, NO_TEMP & 255, (NO_TEMP >> 8) & 255, NO_TEMP & 255, (NO_TEMP >> 8) & 255],
    [255, 0, 0, 0, 0]);
}
// Air quality where the phone is, on the chosen scale (-1 unknown).
function sendAirQuality(lat, lon, mine) {
  var key = CONFIG.aqi === 'us' ? 'us_aqi' : 'european_aqi';
  var xhr = new XMLHttpRequest();
  xhr.open('GET', 'https://air-quality-api.open-meteo.com/v1/air-quality?latitude=' + lat + '&longitude=' + lon + '&current=' + key, true);
  xhr.onload = function () {
    try {
      if (mine !== localGen) return;
      var v = JSON.parse(xhr.responseText).current[key];
      sendDict({ AQI: typeof v === 'number' ? Math.round(v) : -1 });
    } catch (e) { console.log('TT: air quality parse error ' + e); if (mine === localGen) sendDict({ AQI: -1 }); }
  };
  // No reading: clear it, so an earlier place's air quality never stands for this one.
  xhr.onerror = function () { console.log('TT: air quality request failed'); if (mine === localGen) sendDict({ AQI: -1 }); };
  xhr.send();
}
function fallbackPlace() {
  var m = CONFIG.main, all = CONFIG.timeRows.concat([m.home, m.fixed]);
  for (var i = 0; i < all.length; i++) if (all[i] && all[i].city && all[i].tz === WATCH_TZ) return all[i];
  return null;
}
// What needs the weather where the phone is: the weather row, its slot items, sun times,
// rain, high and low, air quality, and the accent that follows the temperature.
var LOCAL_WX_ITEMS = ['weatherIcon', 'weatherCond', 'temperature', 'sun', 'rain', 'hiLo', 'aqi', 'weatherHere'];
function localWeatherShown() {
  return CONFIG.layout.indexOf('L') >= 0 || CONFIG.colors.mode === 'temperature' ||
    LOCAL_WX_ITEMS.some(function (x) { return shown(x); });
}
function fetchWeather() {
  var mine = ++localGen;             // a newer lookup makes this one's answer stale
  if (!localWeatherShown()) { fetchPlaces(); return; }   // no location asked, nothing sent
  navigator.geolocation.getCurrentPosition(function (pos) {
    if (mine === localGen && localWeatherShown()) sendLocalWeather(pos.coords.latitude, pos.coords.longitude, mine);   // still wanted
  }, function (err) {
    console.log('TT: geolocation error ' + err.code);
    if (mine !== localGen || !localWeatherShown()) return;   // stale, or no longer wanted
    var p = fallbackPlace();
    if (p) sendLocalWeather(p.city.lat, p.city.lon, mine);
    else sendDict({ RAIN_AT: 0, TEMPERATURE: NO_TEMP, CONDITIONS: '', WX_ICON: 0, AQI: -1,   // nowhere known: no old city's weather
                    WX_EXTRA: wxExtraUnknown() });
  }, { timeout: 15000, maximumAge: 600000 });
  fetchPlaces();                     // time rows and place weather (sends the face)
}

// Next calendar event from the private build's own endpoint (config.js is gitignored).
// Both are needed: the token goes as an Authorization Bearer header, never in the URL.
var CAL_URL = '', CAL_TOKEN = '';
try { var calConfig = require('./config'); CAL_URL = calConfig.CAL_URL || ''; CAL_TOKEN = calConfig.CAL_TOKEN || ''; } catch (e) { CAL_URL = CAL_TOKEN = ''; }

// The watch font has plain ASCII only: accents dropped (é -> e), anything else becomes '?'.
function plain(t, max) {
  t = String(t || '');
  if (t.normalize) t = t.normalize('NFD').replace(/[\u0300-\u036f]/g, '');
  t = t.replace(/[\r\n\t]+/g, ' ').replace(/[^\x20-\x7E]+/g, '?').replace(/\s+/g, ' ').trim();
  return t.length > max ? t.slice(0, max) : t;
}

// Next meeting from the phone's own calendar (the Pebble app's calendar/event source, the
// Calendar permission): the next events across the calendars enabled in the Pebble app, for
// 7 days. The same three as the server sends: the one on now, the next one, tomorrow's all-day.
var CAL_EVENTS = null, calSub = null;
function shapeText(p) { return p && (p.shortText && p.shortText.text || p.longText && p.longText.text) || ''; }
function shapeTime(p) { return p && p.timestamp && typeof p.timestamp.value === 'number' ? p.timestamp.value : 0; }
function calendarEvents(env) {
  return ((env && env.instances) || []).map(function (i) {
    var p = i.properties || {};
    return { title: plain(shapeText(p.name), 39), start: shapeTime(p.starts_at), end: shapeTime(p.ends_at),
             allDay: !!(p.all_day && p.all_day.boolean && p.all_day.boolean.value) };
  }).filter(function (e) { return e.start > 0; }).sort(function (a, b) { return a.start - b.start; });
}
function calendarPicks(events, now) {
  var t = Math.floor(now / 1000), d = new Date(now);
  var timed = events.filter(function (e) { return !e.allDay; });
  var cur = timed.filter(function (e) { return e.start <= t && t < e.end; })[0] || null;
  // a meeting that has just started stays the next one for 2 minutes: the watch buzzes on it
  var next = timed.filter(function (e) { return e.start > t - 120; })[0] || null;
  // an all-day event's date is its start's UTC date (the calendar keeps it at UTC midnight); the
  // watch gets the local midnight of that date, so it shows until then
  var tm = new Date(d.getFullYear(), d.getMonth(), d.getDate() + 1);
  var tmr = events.filter(function (e) {
    if (!e.allDay) return false;
    var u = new Date(e.start * 1000);
    return u.getUTCFullYear() === tm.getFullYear() && u.getUTCMonth() === tm.getMonth() && u.getUTCDate() === tm.getDate();
  })[0] || null;
  // (within the watch's 24 hours, also on the night the clocks go back)
  if (tmr) tmr = { title: tmr.title, start: Math.min(Math.floor(tm.getTime() / 1000), t + 86400), end: Math.floor(tm.getTime() / 1000) + 86400 };
  return { cur: cur, next: next, tmr: tmr };
}
function sendCalendar(d) {
  var c = d.cur || {}, n = d.next || {}, m = d.tmr || {};
  sendDict({
    CUR_START: c.start || 0, CUR_END: c.end || 0, CUR_TITLE: c.title || '',
    NXT_START: n.start || 0, NXT_END: n.end || 0, NXT_TITLE: n.title || '',
    TMR_START: m.start || 0, TMR_TITLE: m.title || ''
  });
}
function phoneSourcesAvailable() { return typeof Pebble !== 'undefined' && typeof Pebble.subscribeToSource === 'function'; }
function meetingShown() { return CONFIG.layout.indexOf('K') >= 0 || shown('meeting'); }
// 'auto': this build's own server when it has one, else the phone; 'phone' or 'server' as chosen.
function useServerCalendar() { return CONFIG.calendarSource !== 'phone' && !!CAL_URL && !!CAL_TOKEN; }
// Subscribed only while the face shows the meeting from the phone's calendar.
function syncCalendarSource() {
  var want = meetingShown() && !useServerCalendar() && phoneSourcesAvailable();
  if (want && !calSub) {
    try {
      calSub = Pebble.subscribeToSource({ category: 'calendar', item: 'event', limit: 30,
        onData: function (env) { CAL_EVENTS = calendarEvents(env); sendCalendar(calendarPicks(CAL_EVENTS, Date.now())); },
        onError: function (e) { console.log('TT: calendar source ' + (e && (e.code + ' ' + e.message))); } });
    } catch (e) { console.log('TT: calendar source unavailable ' + e); calSub = null; }
  } else if (!want && calSub) {
    try { calSub.unsubscribe(); } catch (e) { /* gone already */ }
    calSub = null; CAL_EVENTS = null;
  }
}

// Notifications in the phone's shade (Android: the notifications/notification source, the
// Notifications permission): how many, and the newest one's app and title.
var notifSub = null, notifPending = null;   // the latest snapshot while it has not reached the watch
var notifFails = 0, notifFailAt = 0;        // failed sends in a row: the retries back off, 1 to 30 minutes
function sendNotifications(d, fresh) {
  if (fresh) notifFails = 0;   // a new snapshot starts without the old one's backoff
  notifPending = d;
  sendDict(d, function () { if (notifPending === d) { notifFails++; notifFailAt = Date.now(); } },
              function () { if (notifPending === d) notifFails = 0; });
  // a new snapshot (onData) goes at once; a failed one is retried by syncNotifications
  // offered again with each sync until a newer one replaces it; sendDict skips it once delivered
}
function notificationsShown() { return CONFIG.layout.indexOf('N') >= 0 || shown('notifications'); }
function notificationDict(env) {
  var list = (env && env.instances) || [], top = list[0] && list[0].properties || {};
  return { NOTIF_COUNT: list.length, NOTIF_APP: list.length ? plain(shapeText(top.app), 15) : '',
           NOTIF_TITLE: list.length ? plain(shapeText(top.name), 39) : '' };
}
function syncNotificationSource() {
  var want = notificationsShown() && phoneSourcesAvailable();
  if (want && !notifSub) {
    try {
      notifSub = Pebble.subscribeToSource({ category: 'notifications', item: 'notification', limit: 50,
        onData: function (env) { sendNotifications(notificationDict(env), true); },
        onError: function (e) {
          console.log('TT: notifications source ' + (e && e.code));
          // no permission: the watch shows -- (not the last title that came in)
          if (e && e.code === 'PERMISSION_DENIED') sendNotifications({ NOTIF_COUNT: -2, NOTIF_APP: '', NOTIF_TITLE: '' }, true);
        } });
    } catch (e) { console.log('TT: notifications source unavailable ' + e); notifSub = null; }
  } else if (!want && notifSub) {
    try { notifSub.unsubscribe(); } catch (e) { /* gone already */ }
    notifSub = null; notifPending = null;   // a new subscription starts from its own first snapshot
  }
}

var calGen = 0;   // bumped when the source changes: a reply for the old one is dropped
function syncNotifications() {
  syncNotificationSource();
  retryNotification();
}
function retryNotification() {
  if (!notifPending || !notifSub) return;
  if (notifFails && Date.now() - notifFailAt < Math.min(Math.pow(2, notifFails - 1), 30) * MIN) return;   // backing off
  sendNotifications(notifPending);   // the latest, again (sendDict skips it once the watch has it)
}
function fetchCalendar() {
  syncCalendarSource();
  syncNotifications();
  if (!useServerCalendar()) {   // the phone's calendar: the picks move on with the time
    if (CAL_EVENTS) sendCalendar(calendarPicks(CAL_EVENTS, Date.now()));
    return;
  }
  var xhr = new XMLHttpRequest(), gen = ++calGen;   // each request its own number: only the newest one's reply counts
  lastCal = Date.now();
  xhr.open('GET', CAL_URL, true);
  xhr.setRequestHeader('Authorization', 'Bearer ' + CAL_TOKEN);
  xhr.onload = function () {
    if (gen !== calGen || !useServerCalendar()) return;   // the source changed meanwhile
    if (xhr.status !== 200) { console.log('TT: calendar request refused ' + xhr.status); return; }   // a refused token is not an empty calendar
    try {
      sendCalendar(JSON.parse(xhr.responseText));
    } catch (e) { console.log('TT: calendar reply unreadable'); }   // (the error could quote a title)
  };
  xhr.onerror = function () { console.log('TT: cal request failed'); };
  xhr.send();
}

function updateAll() {
  sendZones();
  fetchWeather();                    // also fetches the zone temperatures
  fetchCalendar();
}

// Power-zone driven scheduling. The watch sends POWER_ZONE (0 normal / 1 slower /
// 2 quiet); a single 1-min master timer fetches each feed at that zone's interval,
// so overnight we hit Bluetooth + GPS far less often.
var PZONE = 0;
var MIN = 60 * 1000;
var lastTz = 0, lastWx = 0, lastCal = 0;
var IV = {                 // minutes per zone: [normal, slower, quiet]
  tz:  [10, 10, 10],
  wx:  [30, 60, 120],
  cal: [15, 30, 60]
};
function due(last, mins) { return Date.now() - last >= mins * MIN; }
function masterTick() {
  var z = PZONE, rf = CONFIG.refresh || {};
  // the chosen weather and calendar intervals; overnight (slower, quiet) 2 and 4 times as long
  var w = rf.weather || 30, c = rf.calendar || 15;
  IV.wx = [w, Math.min(w * 2, 120), Math.min(w * 4, 120)];   // never past 2 hours: weather 3 hours old shows as --
  IV.cal = [c, c * 2, c * 4];
  if (due(lastTz, IV.tz[z]))  { sendZones(); lastTz = Date.now(); }
  if (due(lastWx, IV.wx[z]))  { fetchWeather(); lastWx = Date.now(); }
  // the phone's calendar and notifications are checked every minute (cheap, no network, and only a
  // change reaches the watch: sendDict); only a
  // private build's server is fetched on its own interval
  if (!useServerCalendar() || due(lastCal, IV.cal[z])) { fetchCalendar(); if (useServerCalendar()) lastCal = Date.now(); }
  else syncNotifications();   // notifications every minute whatever the calendar does
}

// --- settings page ------------------------------------------------------------

// What the settings page needs: the current settings, the base it resets to, and the
// choices it offers.
function settingsInfo() {
  return {
    version: SETTINGS.VERSION,
    settings: SETTINGS.normalize(FACE),
    watch: watchModel(),                       // what this watch can show: round, heart rate, its rows
    base: SETTINGS.normalize(SETTINGS.baseFor(BASE, watchModel())),
    saved: DOC.stored,
    calendarServer: !!CAL_URL && !!CAL_TOKEN,                 // a private build with its own calendar endpoint
    phoneSources: phoneSourcesAvailable(),     // the Pebble app reads the phone's calendar and notifications                         // a settings document is stored (else the base shows)
    format: SETTINGS.FORMAT,
    presets: DOC.doc.presets.map(function (p) { return { id: p.id, name: p.name, face: DOC.faces[p.id] }; }),   // faces: the picker's previews
    active: DOC.doc.active, maxPresets: SETTINGS.MAX_PRESETS,
    readOnly: DOC.readOnly,                    // made by a newer version: shown, not changed
    repaired: DOC.repaired[DOC.doc.active] || [],   // parts of this face that took their defaults
    zones: Object.keys(TZ_KNOWN).sort(),
    phone: { fahrenheit: phoneFahrenheit(), monthFirst: phoneMonthFirst(), locale: locale() },   // what "auto" gives
    icons: Object.keys(BADGE_ICONS),
    glyphs: BADGE_ICONS,                       // icon name -> its glyph in the face's font (preview)
    optionDefaults: SETTINGS.OPTION_DEFAULTS,
    choices: SETTINGS.CHOICES, refreshChoices: SETTINGS.REFRESH, meetingLeads: SETTINGS.MEETING_LEADS,   // the page offers exactly these
    items: SETTINGS.ITEMS, maxRows: SETTINGS.MAX_ROWS,
    colors: COLORS.pageInfo()
  };
}

// New settings take effect at once: zone rows, badge and layout go to the watch, and the
// zone temperatures are fetched for the cities now shown.
// The change is already stored, so a send error is only logged: the next sync retries.
function applySettings(next) {
  forgetDelivered();   // a save sends the face in full, as a fresh start does
  var wasF = useFahrenheit(), wasAqi = CONFIG.aqi, wasCal = useServerCalendar();
  FACE = next;
  CONFIG = SETTINGS.forModel(next, watchModel());
  if (useServerCalendar() !== wasCal) { calGen++; CAL_EVENTS = null; sendCalendar({}); }   // the other source's meetings must not stay
  try { fetchCalendar(); } catch (e) { console.log('TT: calendar apply failed'); }   // (the error could quote the token)   // (un)subscribe as the face asks
  if (CONFIG.aqi !== wasAqi) sendDict({ AQI: -1 });   // the old scale's number must not stay under AQ
  if (useFahrenheit() !== wasF) { unitGen++; WX = {}; }   // readings in the old unit must not show with the new one
  try {
    sendZones();
    fetchWeather();                  // the weather row, the time rows and place weather
  } catch (e) { console.log('TT: apply failed ' + e); }
}

// The phone's units arrive (and change) here; only matters for settings left on "auto".
function onPhoneUnits(env) {
  try {
    var wasF = useFahrenheit(), wasOpts = optionsBits();
    PHONE.temp = unitText(env, 'temperature') || PHONE.temp;
    PHONE.locale = unitText(env, 'locale') || PHONE.locale;
    if (useFahrenheit() !== wasF) { unitGen++; WX = {}; }
    if (optionsBits() !== wasOpts) sendZones();
    if (useFahrenheit() !== wasF) fetchWeather();   // also fetches the zone temperatures
  } catch (e) { console.log('TT: phone units failed ' + e); }
}

// A face from the page, checked and completed: { face } or { errors }. The countdown is the
// instant its date and time meant when saved (the phone's zone then), so it does not move
// when the phone later changes time zone.
function checkFace(given) {
  var g = (given && typeof given === 'object') ? SETTINGS.withDefaults(given) : given;
  var errors = SETTINGS.validate(g, TZ_KNOWN, BADGE_ICONS);
  if (errors.length) return { errors: errors };
  var face = SETTINGS.normalize(g), oldCd = CONFIG.countdown || {};
  // a draft that still carries its instant (not edited since: the page drops it on an edit, and
  // an import keeps the exported one) keeps it; else the same date and time keeps the saved one
  var givenUtc = given && given.countdown && given.countdown.utc;
  face.countdown.utc = givenUtc && face.countdown.at ? givenUtc
    : face.countdown.at === oldCd.at && oldCd.utc ? oldCd.utc : countdownAt(face.countdown.at);
  if (!face.countdown.utc) delete face.countdown.utc;
  return { face: face };
}
function store() { if (STORE) SETTINGS.saveDoc(STORE, DOC); }
// The document as it is, to put back when a write fails (the phone then reports it).
function snapshot() { return { doc: JSON.parse(JSON.stringify(DOC.doc)), faces: Object.assign({}, DOC.faces), repaired: Object.assign({}, DOC.repaired) }; }
function restore(b) { DOC.doc = b.doc; DOC.faces = b.faces; DOC.repaired = b.repaired; }
function commit(change) {
  var before = snapshot();
  change();
  try { store(); } catch (e) { restore(before); throw e; }
}

// Messages from the settings page: { type: 'get' | 'set' | 'reset', settings? }.
function onConfigMessage(m) {
  if (!m || typeof m !== 'object') return { ok: false, errors: ['bad message'] };
  if (m.type === 'get') return { ok: true, info: settingsInfo() };
  var NEWER = ['These settings were saved by a newer version of the watchface. Update the app to change them.'];
  // Export and import convert between the page's working shape and the stored rows.
  // (export changes nothing: the countdown keeps the instant it was saved with)
  if (m.type === 'export') {
    var g0 = (m.settings && typeof m.settings === 'object') ? SETTINGS.withDefaults(m.settings) : m.settings;
    var exErr = SETTINGS.validate(g0, TZ_KNOWN, BADGE_ICONS);
    if (exErr.length) return { ok: false, errors: exErr };
    return { ok: true, face: SETTINGS.toRows(SETTINGS.normalize(g0)) };
  }
  if (m.type === 'import') {   // pasted rows: the editor's shape, and what had to take its default
    var im = SETTINGS.loadFace(m.settings, TZ_KNOWN, BADGE_ICONS, BASE);
    if (im.newer || !im.face) return { ok: false, errors: NEWER };
    if (im.repaired.indexOf('all') >= 0) return { ok: false, errors: ['not settings this watchface can read'] };
    return { ok: true, settings: im.face, repaired: im.repaired };
  }
  // Save and Reset name the preset the page edits: if another became active meanwhile (a lost
  // reply, a second page) nothing is changed.
  var STALE = ['The active preset changed since this page loaded. Close the settings and open them again.'];
  if ((m.type === 'set' || m.type === 'reset') && m.preset !== undefined && m.preset !== DOC.doc.active) return { ok: false, errors: STALE };
  if (m.type === 'set') {
    if (DOC.readOnly) return { ok: false, errors: NEWER };
    var checked = checkFace(m.settings);
    if (checked.errors) return { ok: false, errors: checked.errors };
    commit(function () { DOC.faces[DOC.doc.active] = checked.face; });
    applySettings(checked.face);
    return { ok: true, info: settingsInfo() };
  }
  if (m.type === 'reset') {   // the active preset back to the base
    if (DOC.readOnly) return { ok: false, errors: NEWER };
    commit(function () { DOC.faces[DOC.doc.active] = SETTINGS.normalize(SETTINGS.baseFor(BASE, watchModel())); });
    applySettings(DOC.faces[DOC.doc.active]);
    return { ok: true, info: settingsInfo() };
  }
  // Presets: { type: 'preset', op: 'switch' | 'new' | 'rename' | 'delete', id?, name?, settings? }.
  // 'new' stores `settings` (the page's draft) as a new preset and makes it the active one.
  if (m.type === 'preset') {
    if (DOC.readOnly) return { ok: false, errors: NEWER };
    var was = FACE, before = snapshot();
    var list = DOC.doc.presets, p = null;
    for (var i = 0; i < list.length; i++) if (list[i].id === m.id) p = list[i];
    if (m.op === 'switch') {
      if (!p) return { ok: false, errors: ['preset: not found'] };
      DOC.doc.active = p.id;
    } else if (m.op === 'new') {
      if (list.length >= SETTINGS.MAX_PRESETS) return { ok: false, errors: ['presets: at most ' + SETTINGS.MAX_PRESETS] };
      if (!SETTINGS.presetName(m.name)) return { ok: false, errors: ['preset name: 1-24 characters'] };
      var c = checkFace(m.settings);
      if (c.errors) return { ok: false, errors: c.errors };
      var id = SETTINGS.newID(list);
      list.push({ id: id, name: m.name, face: c.face });
      DOC.faces[id] = c.face;
      DOC.doc.active = id;
    } else if (m.op === 'rename') {
      if (!p) return { ok: false, errors: ['preset: not found'] };
      if (!SETTINGS.presetName(m.name)) return { ok: false, errors: ['preset name: 1-24 characters'] };
      p.name = m.name;
    } else if (m.op === 'delete') {
      if (!p) return { ok: false, errors: ['preset: not found'] };
      if (list.length < 2) return { ok: false, errors: ['presets: the last one stays'] };
      list.splice(list.indexOf(p), 1);
      delete DOC.faces[p.id]; delete DOC.repaired[p.id];
      if (DOC.doc.active === p.id) DOC.doc.active = list[0].id;
    } else return { ok: false, errors: ['preset: unknown change ' + m.op] };
    try { store(); } catch (e) { restore(before); throw e; }   // not stored: as it was
    if (DOC.faces[DOC.doc.active] !== was) applySettings(DOC.faces[DOC.doc.active]);
    return { ok: true, info: settingsInfo() };
  }
  return { ok: false, errors: ['unknown message ' + m.type] };
}

if (typeof Pebble !== 'undefined') {
  Pebble.addEventListener('configmessage', function (e) {
    var reply;
    // A throw may come after the change was stored: no list of problems, so the page
    // says the outcome is unknown instead of "nothing changed".
    try { reply = onConfigMessage(e.data); } catch (err) { console.log('TT: settings message failed ' + err); reply = { ok: false, errors: [] }; }
    e.respond(reply);
  });

  Pebble.addEventListener('ready', function () {
    console.log('Kojipu Watch PebbleKit JS ready');
    // The watch is known now: until something is saved, the face is this watch's starting one.
    if (!DOC.stored && !DOC.readOnly) FACE = DOC.faces[DOC.doc.active] = SETTINGS.baseFor(BASE, watchModel());
    CONFIG = SETTINGS.forModel(FACE, watchModel());
    if (typeof Pebble.subscribeToSource === 'function') {
      try {
        Pebble.subscribeToSource({ category: 'preferences', item: 'units', onData: onPhoneUnits,
          onError: function (e) { console.log('TT: units source error ' + JSON.stringify(e)); } });
      } catch (e) { console.log('TT: no units source ' + e); }
    }
    startedAt = Date.now();
    updateAll();
    lastTz = lastWx = lastCal = Date.now();
    setInterval(masterTick, MIN);
  });

  Pebble.addEventListener('appmessage', function (e) {
    if (!e.payload) return;
    // the watch has (re)started: it may have lost what this phone code thinks it has (a fresh
    // start of the phone code sends everything anyway)
    var all = e.payload.REQUEST_WEATHER && Date.now() - startedAt > 30000, wx = false;
    if (typeof e.payload.WATCH_TZ === 'string' && e.payload.WATCH_TZ !== WATCH_TZ) {
      WATCH_TZ = e.payload.WATCH_TZ;
      try { localStorage.setItem('tt_watch_tz', WATCH_TZ); } catch (err) { /* ignore */ }
      wx = true;                     // travelled: the weather row follows
    }
    if (all) { forgetDelivered(); updateAll(); }   // (one weather fetch for the whole message)
    else if (wx) fetchWeather();
    if (e.payload.POWER_ZONE !== undefined && e.payload.POWER_ZONE !== null) {
      PZONE = e.payload.POWER_ZONE; if (PZONE < 0 || PZONE > 2) PZONE = 0;
    }
  });
}

// For the node test harness (no effect in the Pebble runtime).
if (typeof module !== 'undefined') module.exports = {
  calendarEvents: calendarEvents, calendarPicks: calendarPicks, notificationDict: notificationDict, plain: plain, wxExtraBytes: wxExtraBytes, rainWarning: rainWarning, countdownAt: countdownAt, TZ_ALIAS: TZ_ALIAS, TZ_KNOWN: TZ_KNOWN, tzOffset: tzOffset, fnv1a: fnv1a, zrowsBytes: zrowsBytes, wrowsBytes: wrowsBytes, weatherIcon: weatherIcon, conditionText: conditionText, TZ_RULES: TZ_RULES, CONFIG: CONFIG, DEFAULTS: DEFAULTS,
  BASE: BASE, BADGE_ICONS: BADGE_ICONS, onConfigMessage: onConfigMessage, onPhoneUnits: onPhoneUnits,
  optionsBits: optionsBits, sendDict: sendDict, forgetDelivered: forgetDelivered,
  notifTest: { send: function (d) { sendNotifications(d, true); }, sync: function () { notifSub = notifSub || {}; retryNotification(); },
               reset: function () { notifSub = null; notifPending = null; notifFails = 0; notifFailAt = 0; } } };
