#!/usr/bin/env node
// The settings model and the settings page's messages (get / set / reset), with the
// Pebble runtime stubbed: what reaches the watch, what is stored, what is refused.
//
// Run: node test/settings.test.js

var store = {};
global.localStorage = {
  getItem: function (k) { return Object.prototype.hasOwnProperty.call(store, k) ? store[k] : null; },
  setItem: function (k, v) { store[k] = String(v); },
  removeItem: function (k) { delete store[k]; }
};
var sent = [], listeners = {};
global.Pebble = {
  addEventListener: function (type, fn) { listeners[type] = fn; },
  sendAppMessage: function (dict) { sent.push(dict); }
};
// Requests stay pending until the test answers them (to replay replies out of order).
var xhrs = [];
global.XMLHttpRequest = function () { xhrs.push(this); };
global.XMLHttpRequest.prototype = {
  open: function (m, url) { this.url = url; this.headers = {}; }, send: function () {},
  setRequestHeader: function (k, v) { this.headers[k] = v; },
  status: 200,
  answer: function (body) { this.responseText = JSON.stringify(body); this.onload(); }
};

// A Czech phone with no GPS fix (Node's own navigator says en-US).
var geoCalls = 0;   // location lookups the phone code asked for
Object.defineProperty(global, 'navigator', { configurable: true, value: {
  language: 'cs-CZ', geolocation: { getCurrentPosition: function (ok, fail) { geoCalls++; fail({ code: 2 }); } } } });
var tt = require('../src/pkjs/index.js');
var S = require('../src/pkjs/settings.js');
var COL = require('../src/pkjs/colors.js');

var fails = 0;
function check(name, cond, detail) {
  if (!cond) { fails++; console.log('FAIL ' + name + (detail ? '\n  ' + detail : '')); }
  else console.log('OK   ' + name);
}
function ask(message) {          // as the page does it: through the configmessage event
  var reply;
  listeners.configmessage({ data: message, respond: function (r) { reply = r; } });
  return reply;
}
function copy(o) { return JSON.parse(JSON.stringify(o)); }
// The active preset's face as stored, in the editor's shape (null before anything is saved).
function storedFace() {
  var d = JSON.parse(store[S.DOC_KEY] || 'null');
  if (!d) return null;
  var p = d.presets.filter(function (x) { return x.id === d.active; })[0];
  return S.fromRows(p.face).face;
}
// A face as the phone reads it back from storage (stored as rows, then loaded).
function reload(face) { return S.loadFace(S.toRows(face), tt.TZ_KNOWN, tt.BADGE_ICONS, tt.BASE).face; }

// The base settings (preset or public defaults) are valid as they stand.
check('base is valid', S.validate(tt.BASE, tt.TZ_KNOWN, tt.BADGE_ICONS).length === 0,
  S.validate(tt.BASE, tt.TZ_KNOWN, tt.BADGE_ICONS).join('; '));
check('public defaults are valid', S.validate(tt.DEFAULTS, tt.TZ_KNOWN, tt.BADGE_ICONS).length === 0,
  S.validate(tt.DEFAULTS, tt.TZ_KNOWN, tt.BADGE_ICONS).join('; '));

// get
var r = ask({ type: 'get' });
check('get answers', r && r.ok && r.info.settings.layout === tt.BASE.layout && r.info.saved === false);
check('get lists zones and icons', r.info.zones.indexOf('Asia/Tokyo') >= 0 && r.info.icons.indexOf('heart') >= 0 &&
  r.info.icons.indexOf('battery_full') < 0);

// set: a valid change is stored and sent to the watch at once
var next = copy(tt.DEFAULTS);
next.timeRows = [
  { code: 'LON', tz: 'Europe/London', city: { name: 'London', lat: 51.5072, lon: -0.1276 }, weather: true, icon: 'daynight' },
  { code: 'TYO', tz: 'Asia/Tokyo', city: null, weather: false, icon: 'daynight' }
];
next.badge = { icon: 'heart', text: 'HI' };
next.layout = 'HTTLZZHE';
sent = [];
r = ask({ type: 'set', settings: next });
check('set accepted', r && r.ok, JSON.stringify(r && r.errors));
var stored = storedFace();
check('set stored with version', stored && stored.version === S.VERSION && stored.layout === 'HTTLZZHE');
var zones = sent.filter(function (d) { return d.LAYOUT; })[0];
check('set reached the watch', zones && zones.LAYOUT === 'HTTLZZHE' && zones.BADGE_TEXT === 'HI' &&
  zones.BADGE_ICON === tt.BADGE_ICONS.heart, JSON.stringify(zones));
function rd32(b, i) { return (b[i] | b[i + 1] << 8 | b[i + 2] << 16 | b[i + 3] << 24) >>> 0; }
function rd16(b, i) { var v = b[i] | b[i + 1] << 8; return v >= 0x8000 ? v - 0x10000 : v; }
var zb = zones && zones.ZROWS;
check('time rows reach the watch: local Main Clock, LON then TYO with zone hash and offset',
  zb && zb[0] === 1 && zb[1] === 0 && zb[6] === 0 && zb[7] === 2 &&
  String.fromCharCode(zb[8], zb[9], zb[10]) === 'LON' && rd32(zb, 11) === tt.fnv1a('Europe/London') &&
  (rd32(zb, 15) | 0) === tt.tzOffset('Europe/London', new Date()) &&
  String.fromCharCode(zb[22], zb[23], zb[24]) === 'TYO' && (rd32(zb, 29) | 0) === 32400 && zb.length === 8 + 2 * 14,
  JSON.stringify(zb));
check('the zone hash is FNV-1a 32 like the watch', tt.fnv1a('a') === 0xe40c292c && tt.fnv1a('') === 0x811c9dc5);

// set: invalid settings are refused and change nothing
var before = store[S.DOC_KEY];
function refused(name, mutate, expect) {
  var bad = copy(next); mutate(bad);
  sent = [];
  var rr = ask({ type: 'set', settings: bad });
  var hit = rr && !rr.ok && rr.errors.some(function (e) { return e.indexOf(expect) >= 0; });
  check('refused: ' + name, hit && store[S.DOC_KEY] === before && sent.length === 0,
    JSON.stringify(rr && rr.errors));
}
refused('layout without a Main Clock', function (b) { b.layout = 'DLKZZHEE'; }, 'layout');
refused('layout with split big time', function (b) { b.layout = 'DTLTZZKH'; }, 'layout');
refused('big and small Main Clock', function (b) { b.layout = 'MTTLZZKE'; }, 'layout');
refused('layout repeats a row', function (b) { b.layout = 'HTTLLZZE'; }, 'layout');
refused('time rows not matching the layout', function (b) { b.layout = 'HTTLZZZE'; }, 'timeRows');
refused('a JavaScript name as a zone, with a city', function (b) { b.timeRows[0].tz = 'constructor'; }, 'unknown time zone');
refused('unknown time zone without a city', function (b) { b.timeRows[1].tz = 'Mars/Base'; }, 'unknown time zone');
refused('lower-case code', function (b) { b.timeRows[0].code = 'lon'; }, 'code');
refused('4-letter code', function (b) { b.timeRows[0].code = 'LOND'; }, 'code');
refused('bad city', function (b) { b.timeRows[0].city = { name: 'X', lat: 95, lon: 0 }; }, 'bad city');
refused('weather not a switch', function (b) { b.timeRows[0].weather = 'yes'; }, 'weather on or off');
refused('unknown icon kind', function (b) { b.timeRows[0].icon = 'flag'; }, 'icon one of');
refused('home mode without a home', function (b) { b.main = { mode: 'home', home: null, fixed: null }; }, 'main.home');
refused('unknown Main Clock mode', function (b) { b.main = { mode: 'auto', home: null, fixed: null }; }, 'main');
refused('place weather without a city', function (b) {
  b.layout = 'HTTLZZWE'; b.weatherRows = [{ code: 'OSA', tz: 'Asia/Tokyo', city: null }];
}, 'needs a city');
refused('badge icon from the big set', function (b) { b.badge.icon = 'battery_full'; }, 'unknown icon');
refused('badge text too long', function (b) { b.badge.text = new Array(52).join('X'); }, 'badge');   // 51
refused('badge text not plain', function (b) { b.badge.text = 'HÉLLO'; }, 'badge');
var cityZone = copy(next); cityZone.timeRows[0] = { code: 'BOI', tz: 'America/Boise', city: { name: 'Boise', lat: 43.615, lon: -116.2 }, weather: true, icon: 'weather' };
check('a zone the rules do not know is fine with a city', S.validate(cityZone, tt.TZ_KNOWN, tt.BADGE_ICONS).length === 0,
  S.validate(cityZone, tt.TZ_KNOWN, tt.BADGE_ICONS).join('; '));
var small7 = copy(next); small7.layout = 'MZZZZZZZ'; small7.slotRows = [];
small7.timeRows = 'ABCDEFG'.split('').map(function (c) { return { code: c, tz: 'UTC', city: null, weather: false, icon: 'none' }; });
check('small Main Clock with 7 time rows', S.validate(small7, tt.TZ_KNOWN, tt.BADGE_ICONS).length === 0,
  S.validate(small7, tt.TZ_KNOWN, tt.BADGE_ICONS).join('; '));
var homeMode = copy(next); homeMode.main = { mode: 'home', fixed: null,
  home: { code: 'OSA', tz: 'Asia/Tokyo', city: { name: 'Osaka', lat: 34.6937, lon: 135.5023 } } };
check('home mode with a home', S.validate(homeMode, tt.TZ_KNOWN, tt.BADGE_ICONS).length === 0);
var noIcon = copy(next); noIcon.badge = { icon: '', text: 'WWWW' };
check('4-character badge without icon accepted', S.validate(noIcon, tt.TZ_KNOWN, tt.BADGE_ICONS).length === 0);
var longB = copy(next); longB.badge = { icon: 'heart', text: 'HAPPY BIRTHDAY TO THE BEST FRIEND IN THE WORLD!!!!' };
check('50-character badge with icon accepted (it scrolls)', longB.badge.text.length === 50 && S.validate(longB, tt.TZ_KNOWN, tt.BADGE_ICONS).length === 0);
var tooLongB = copy(longB); tooLongB.badge.text += '!';
check('51-character badge refused', S.validate(tooLongB, tt.TZ_KNOWN, tt.BADGE_ICONS).length > 0);

// Home mode: home goes to the watch ahead of the rows (the watch swaps them).
sent = [];
r = ask({ type: 'set', settings: homeMode });
var hz = sent.filter(function (d) { return d.ZROWS; })[0].ZROWS;
check('home mode: mode 1, home row first', r.ok && hz[1] === 1 && hz[6] === 1 && hz[7] === 2 &&
  String.fromCharCode(hz[8], hz[9], hz[10]) === 'OSA' && rd32(hz, 11) === tt.fnv1a('Asia/Tokyo') && hz.length === 8 + 3 * 14,
  JSON.stringify(hz));
ask({ type: 'set', settings: next });
before = store[S.DOC_KEY];

check('load saved', storedFace().layout === 'HTTLZZHE');

// reset: back to the base, storage cleared, watch told
sent = [];
r = ask({ type: 'reset' });
var z2 = sent.filter(function (d) { return d.LAYOUT; })[0];
check('reset: the active preset back to the base, stored, watch told', r && r.ok && r.info.saved === true &&
  storedFace().layout === tt.BASE.layout &&
  r.info.settings.layout === tt.BASE.layout && z2 && z2.LAYOUT === tt.BASE.layout);

// One weather request for every place with a city; its reply fills the time rows (ZROWS).
r = ask({ type: 'set', settings: next });
var pReq = xhrs.filter(function (x) { return /timezone=auto/.test(x.url); }).pop();
check('places fetched in one request', pReq && /latitude=51\.5072/.test(pReq.url) && /weather_code/.test(pReq.url), pReq && pReq.url);
var moved = copy(next); moved.timeRows[0].city = { name: 'London', lat: 51.6, lon: -0.2 };
ask({ type: 'set', settings: moved });
var newReq = xhrs.filter(function (x) { return /timezone=auto/.test(x.url); }).pop();
sent = [];
pReq.answer({ current: { temperature_2m: 5, is_day: 0, weather_code: 0 }, utc_offset_seconds: 0 });
check('stale places reply dropped', sent.length === 0, JSON.stringify(sent));
newReq.answer({ current: { temperature_2m: 20.4, is_day: 1, weather_code: 3 }, utc_offset_seconds: 0 });
var wz = sent.filter(function (d) { return d.ZROWS; })[0];
check('places reply reaches the time rows: temperature and day icon', wz && rd16(wz.ZROWS, 8 + 11) === 20 && wz.ZROWS[8 + 13] === 1 &&
  rd16(wz.ZROWS, 22 + 11) === -1000 && wz.ZROWS[22 + 13] === 255, JSON.stringify(wz && wz.ZROWS));
var fUnit = copy(next); fUnit.units = { clock: '24', temp: 'F', date: 'DM' };
sent = [];
ask({ type: 'set', settings: fUnit });
var fz = sent.filter(function (d) { return d.ZROWS; })[0];
check('a unit switch does not resend old readings', fz && rd16(fz.ZROWS, 8 + 11) === -1000, JSON.stringify(fz && fz.ZROWS));
check('built-in zones with the same rules: offset known, real name kept', tt.TZ_KNOWN['Europe/Paris'] &&
  tt.tzOffset('Europe/Paris', new Date()) === tt.tzOffset('Europe/Prague', new Date()));
var fixedFar = copy(next); fixedFar.layout = 'DMELZZKH'; fixedFar.main = { mode: 'fixed', home: null,
  fixed: { code: 'BOI', tz: 'America/Boise', city: { name: 'Tokyo?', lat: 35.6762, lon: 139.6503 } } };
ask({ type: 'set', settings: fixedFar });
var bReq = xhrs.filter(function (x) { return /timezone=auto/.test(x.url); }).pop();
sent = [];
bReq.answer([{ current: { temperature_2m: 10, is_day: 1, weather_code: 0 }, utc_offset_seconds: 32400, timezone: 'Asia/Tokyo' },
             { current: { temperature_2m: 10, is_day: 1, weather_code: 0 }, utc_offset_seconds: 3600, timezone: 'Europe/London' }]);
var bz = sent.filter(function (d) { return d.ZROWS; })[0];
check('a reply for another zone does not set a fixed clock', bz && (rd32(bz.ZROWS, 2) | 0) !== 32400, JSON.stringify(bz && bz.ZROWS.slice(0, 8)));
ask({ type: 'set', settings: next });
check('weather icons from WMO codes', tt.weatherIcon(0, true) === 1 && tt.weatherIcon(0, false) === 2 && tt.weatherIcon(61, true) === 6 &&
  tt.weatherIcon(73, true) === 7 && tt.weatherIcon(95, false) === 8 && tt.weatherIcon(45, true) === 9 && tt.weatherIcon(2, false) === 5 &&
  tt.weatherIcon(1, true) === 1 && tt.weatherIcon(1, false) === 2);
check('freezing drizzle and rain: icy rain', [56, 57, 66, 67].every(function (c) { return tt.weatherIcon(c, true) === 11 && tt.conditionText(c) === 'Icy rain'; }) &&
  tt.weatherIcon(65, true) === 6 && tt.conditionText(65) === 'Rain' && tt.conditionText(55) === 'Drizzle');
check('each sky has its own word', [0, 1, 2, 3].map(tt.conditionText).join() === 'Clear,Clear,Cloudy,Overcast');
ask({ type: 'set', settings: next });

// Happy face for clear weather: its own switch per complication.
var hp = copy(next); hp.timeRows[0].icon = 'weather'; hp.timeRows[0].happyClear = true;
hp.weatherHere = { happyClear: true }; hp.weatherItems = { happyClear: false };
sent = [];
ask({ type: 'set', settings: hp });
var hpo = sent.filter(function (d) { return d.OPTIONS !== undefined; })[0];
check('weather row and slot items: their own OPTIONS bits', hpo && (hpo.OPTIONS & 0x80000) && !(hpo.OPTIONS & 0x100000), JSON.stringify(hpo));
[[0, 1, 10, 'clear day: the face'], [0, 0, 2, 'clear night: the moon'], [3, 1, 3, 'cloudy: the cloud']].forEach(function (c) {
  ask({ type: 'set', settings: hp });
  var q = xhrs.filter(function (x) { return /timezone=auto/.test(x.url); }).pop();
  sent = [];
  q.answer({ current: { temperature_2m: 10, is_day: c[1], weather_code: c[0] }, utc_offset_seconds: 0 });
  var hz2 = sent.filter(function (d) { return d.ZROWS; })[0];
  check('time row with the happy face, ' + c[3], hz2 && hz2.ZROWS[8 + 13] === c[2], JSON.stringify(hz2 && hz2.ZROWS));
});
var hp2 = copy(hp); hp2.timeRows[0].happyClear = false;
ask({ type: 'set', settings: hp2 });
var q2 = xhrs.filter(function (x) { return /timezone=auto/.test(x.url); }).pop();
sent = [];
q2.answer({ current: { temperature_2m: 10, is_day: 1, weather_code: 0 }, utc_offset_seconds: 0 });
var hz3 = sent.filter(function (d) { return d.ZROWS; })[0];
var realNow = Date.now, freshIcon = tt.zrowsBytes()[8 + 13];
Date.now = function () { return realNow() + 4 * 3600000; };
var oldIcon = tt.zrowsBytes()[8 + 13];
Date.now = realNow;
check('a city weather reading 4 hours old is left out', freshIcon === 1 && oldIcon === 0, freshIcon + ' ' + oldIcon);
check('time row without it keeps the sun', hz3 && hz3.ZROWS[8 + 13] === 1);
check('happy face must be on or off', ask({ type: 'set', settings: (function () { var b = copy(hp); b.timeRows[0].happyClear = 'yes'; return b; })() }).ok === false &&
  ask({ type: 'set', settings: (function () { var b = copy(hp); b.weatherHere = { happyClear: 1 }; return b; })() }).ok === false);
ask({ type: 'set', settings: next });

// A send error after the change is stored still reports success (the change is in effect).
var realSend = Pebble.sendAppMessage;
Pebble.sendAppMessage = function () { throw new Error('no watch'); };
r = ask({ type: 'set', settings: next });
Pebble.sendAppMessage = realSend;
check('send error after save still ok', r && r.ok && storedFace().timeRows[0].city.lat === 51.5072);

// --- units and options ---------------------------------------------------------
function optsAfter(mutate) {
  var o = copy(next); mutate(o);
  sent = [];
  var rr = ask({ type: 'set', settings: o });
  var d = sent.filter(function (x) { return x.OPTIONS !== undefined; })[0];
  return { r: rr, bits: d && d.OPTIONS };
}
var o1 = optsAfter(function (o) { o.units = { clock: '24', temp: 'C', date: 'DM' }; });
var CA = 0x200000;   // the colon in the accent: on by default
check('options: 24 h, C, DM, defaults -> 1 and the accent colon', o1.r.ok && o1.bits === (1 | CA), JSON.stringify(o1));
var o2 = optsAfter(function (o) {
  o.units = { clock: '12', temp: 'F', date: 'MD' }; o.seconds = 'always';
  o.glance = { on: false, minutes: 3, scroll: false, battery: false, heartRate: false, buzz: false };
  o.calendarBuzz = false; o.cityRows = 'ampm';
});
check('options: every bit', o2.r.ok && o2.bits === (2 | 0x4 | 0x8 | (2 << 4) | 0x40000 | 0x80 | 0x100 | 0x200 |
  0x2000 | 0x4000 | 0x8000 | CA), JSON.stringify(o2));
var fReq = xhrs[xhrs.length - 1];
check('°F asks Open-Meteo for fahrenheit', /temperature_unit=fahrenheit/.test(fReq.url), fReq.url);
var og = optsAfter(function (o) { o.units = { clock: '24', temp: 'C', date: 'DM' };
  o.glance = { on: true, minutes: 2, scroll: true, battery: false, heartRate: true, buzz: true }; });
check('options: one Glance part off, 2 minutes', og.r.ok && og.bits === (1 | 0x4000 | CA), JSON.stringify(og));
var o3 = optsAfter(function (o) { o.units = { clock: '24', temp: 'C', date: 'DM' }; o.timeAlign = 'center'; o.battery = 'number'; });
check('options: centred time and battery number', o3.r.ok && o3.bits === (1 | 0x400 | 0x800 | CA), JSON.stringify(o3));
var o4 = optsAfter(function (o) { o.units = { clock: '24', temp: 'C', date: 'DM' }; o.leadingZero = false; });
check('options: leading zero off', o4.r.ok && o4.bits === (1 | 0x1000 | CA), JSON.stringify(o4));
var o5 = optsAfter(function (o) { o.units = { clock: '24', temp: 'C', date: 'DM' }; o.leadingZero = 'yes'; });
check('options: leading zero must be on or off', !o5.r.ok, JSON.stringify(o5));
// Slot rows: [left, middle, right] per 'H' in the layout, sent as ROWS bytes.
var sr = optsAfter(function (o) { o.layout = 'ETTZZHHH';
  o.slotRows = [['battery', 'calories'], ['steps'], ['heartRate', 'status', 'distance']]; });
var srDict = sent.filter(function (d) { return d.ROWS; })[0];
check('slot rows accepted and sent', sr.r.ok && srDict && JSON.stringify(srDict.ROWS) === JSON.stringify([3, 6, 0, 4, 2, 0, 0, 1, 7, 3]),
  JSON.stringify(srDict && srDict.ROWS));
var four = copy(next); four.layout = 'ETTZHHHH'; four.timeRows = [next.timeRows[0]]; four.slotRows = [['steps'], ['sleep'], ['battery'], ['status']];
check('4 slot rows with a large clock accepted', ask({ type: 'set', settings: four }).ok === true);
ask({ type: 'set', settings: next });
before = store[S.DOC_KEY];
refused('slot rows not matching the layout', function (b) { b.layout = 'ETTZZLHH'; b.slotRows = [['steps']]; }, 'slotRows');
refused('an item twice', function (b) { b.layout = 'ETTZZLHH'; b.slotRows = [['steps'], ['sleep', 'steps']]; }, 'twice');
refused('an empty row', function (b) { b.layout = 'ETTLZZKH'; b.slotRows = [[]]; }, 'slotRows');
refused('4 items in a row', function (b) { b.layout = 'ETTLZZKH'; b.slotRows = [['steps', 'sleep', 'battery', 'status']]; }, 'slotRows');
refused('unknown item', function (b) { b.layout = 'ETTLZZKH'; b.slotRows = [['weather']]; }, 'unknown item');
var hs = optsAfter(function (o) { o.layout = 'ETTZZHHH';
  o.slotRows = [['activeTime', 'deepSleep'], ['heartRateAvg', 'heartRateRange'], ['stepsTypical', 'status', 'battery']]; });
var hsDict = sent.filter(function (d) { return d.ROWS; })[0];
check('health items accepted and sent with ids 8-12', hs.r.ok && hsDict &&
  JSON.stringify(hsDict.ROWS) === JSON.stringify([3, 8, 0, 11, 9, 0, 10, 12, 7, 6]), JSON.stringify(hsDict && hsDict.ROWS));
var oldTheme = copy(next); oldTheme.colors = { bg: 'graphite', accent: 'yellow', mode: 'fixed' };   // valid before
var ot = reload(oldTheme);
check('settings on a retired background still load', ot && ot.colors.bg === 'black' && ot.colors.accent === 'yellow', JSON.stringify(ot && ot.colors));
var fit = S.fitRows([['heartRate', 'status', 'battery']], 'ETTLHHKH');
check('new rows take free defaults', JSON.stringify(fit) === JSON.stringify([['heartRate', 'status', 'battery'],
  ['day', 'badge', 'date'], ['steps', 'distance']]), JSON.stringify(fit));

var idr = sent.length; ask({ type: 'set', settings: (function () { var b = copy(next); b.layout = 'HTTLZZKE'; b.slotRows = [['isoDate', 'temperature']]; return b; })() });
var rowsMsg = sent.slice(idr).filter(function (d) { return d.ROWS; })[0];
check('new items reach the watch with their ids (ISO date 23, temperature 26)', rowsMsg && JSON.stringify(rowsMsg.ROWS) === JSON.stringify([1, 23, 0, 26]), JSON.stringify(rowsMsg && rowsMsg.ROWS));
// The day's extras: dated, two days, rain over the 3 hours from the one under way.
// Tokyo (UTC+9), 30 Nov 2026: unix times as Open-Meteo sends them with timeformat=unixtime.
var T0 = Date.UTC(2026, 10, 29, 15) / 1000;   // local midnight, 30 Nov
var wx = tt.wxExtraBytes({ utc_offset_seconds: 9 * 3600, current: { time: T0 + 10 * 3600 + 900 },
  daily: { time: [T0, T0 + 86400], sunrise: [T0 + 6 * 3600 + 42 * 60, T0 + 86400 + 6 * 3600 + 43 * 60],
           sunset: [T0 + 16 * 3600 + 31 * 60, T0 + 86400 + 16 * 3600 + 30 * 60], temperature_2m_max: [12.4, 9], temperature_2m_min: [3.6, -2] },
  hourly: { time: [10, 11, 12, 13, 14].map(function (h) { return T0 + h * 3600; }), precipitation_probability: [90, 10, 40, 20, 80] } });
function u16(b, i) { return b[i] | b[i + 1] << 8; }
function s16(b, i) { var v = u16(b, i); return v > 32767 ? v - 65536 : v; }
function i32(b, i) { return (b[i] | b[i + 1] << 8 | b[i + 2] << 16 | b[i + 3] << 24); }
check('weather extras: sunrise and sunset as instants, local day 0, high and low for two days', wx.length === 32 && wx[0] === 3 &&
  i32(wx, 1) === T0 + 6 * 3600 + 42 * 60 && i32(wx, 13) === T0 + 86400 + 16 * 3600 + 30 * 60 &&
  u16(wx, 17) === Math.round(Date.UTC(2026, 10, 30) / 86400000) && s16(wx, 19) === 12 && s16(wx, 21) === 4 && s16(wx, 25) === -2, JSON.stringify(wx));
check('rain: the hour under way and the next two (not the one that ended)', wx[27] === 40 && i32(wx, 28) === T0 + 13 * 3600, JSON.stringify(wx.slice(27)));
check('countdown: a date past 2037 is refused by the phone too', tt.countdownAt('2040-01-01T00:00') === 0 && tt.countdownAt('2026-12-12T00:00') > 0);
before = store[S.DOC_KEY];
refused('countdown past 2037', function (b) { b.countdown = { label: 'TRP', at: '2040-01-01T00:00' }; }, 'countdown');
refused('steps goal below 1000', function (b) { b.stepsGoal = 500; }, 'stepsGoal');
refused('countdown on 31 February', function (b) { b.countdown = { label: 'X', at: '2026-02-31T16:00' }; }, 'countdown');
var cd0 = sent.length; ask({ type: 'set', settings: (function () { var b = copy(next); b.countdown = { label: 'TRP', at: '2026-12-12T09:30' }; return b; })() });
var cdMsg = sent.slice(cd0).filter(function (d) { return d.COUNTDOWN !== undefined; })[0];
check('countdown: the instant is fixed when saved', cdMsg && cdMsg.COUNTDOWN === tt.countdownAt('2026-12-12T09:30') && cdMsg.COUNT_LABEL === 'TRP' &&
  storedFace().countdown.utc === cdMsg.COUNTDOWN, JSON.stringify(cdMsg));
before = store[S.DOC_KEY];
refused('the old D letter', function (b) { b.layout = 'DTTLZZHH'; }, 'layout');
var g4 = sent.length; ask({ type: 'set', settings: (function () { var b = copy(next); b.layout = 'HTTLZZKE'; b.slotRows = [['day', 'badge', 'date']]; b.glance.battery = true; return b; })() });
var gopts = sent.slice(g4).filter(function (d) { return d.OPTIONS !== undefined; })[0];
check('no battery item: the Glance battery timer is off', gopts && (gopts.OPTIONS & 0x4000) !== 0, JSON.stringify(gopts));
var col = optsAfter(function (o) { o.colors = { bg: 'cream', accent: 'ocean', mode: 'temperature' }; });
check('colours accepted and sent', col.r.ok && sent.some(function (d) { return d.COLORS && d.COLORS[4] === 3 && d.COLORS[1] === 0xFE; }));
before = store[S.DOC_KEY];
refused('accent unreadable on the background', function (b) { b.colors = { bg: 'white', accent: 'yellow', mode: 'fixed' }; }, 'colors.accent');
refused('unknown clock', function (b) { b.units = { clock: '25', temp: 'C', date: 'DM' }; }, 'units.clock');
refused('glance not a switch', function (b) { b.glance = { on: 'yes', minutes: 1, scroll: true, battery: true, heartRate: true, buzz: true }; }, 'glance');
refused('glance length out of range', function (b) { b.glance = { on: true, minutes: 5, scroll: true, battery: true, heartRate: true, buzz: true }; }, 'glance.minutes');
refused('unknown seconds mode', function (b) { b.seconds = 'sometimes'; }, 'seconds');

refused('units as an array', function (b) { b.units = ['F']; }, 'units');
refused('glance as an array', function (b) { b.glance = []; }, 'glance');

// Settings saved before the options existed load with the defaults filled in.
var old = copy(next); delete old.units; delete old.seconds; delete old.glance; delete old.calendarBuzz; delete old.cityRows;
var loaded = reload(old);
check('old saved settings still load', loaded && loaded.units.clock === 'auto' && loaded.seconds === 'glance' &&
  loaded.glance.on === true && loaded.glance.minutes === 1 && loaded.cityRows === 'weather' && loaded.leadingZero === true, JSON.stringify(loaded));
check('set without options gets defaults', ask({ type: 'set', settings: old }).ok);

// Auto units follow the phone's units source; a reply in the old unit is dropped.
var auto = copy(next); auto.units = { clock: 'auto', temp: 'auto', date: 'auto' };
ask({ type: 'set', settings: auto });
var cReq = xhrs.filter(function (x) { return /latitude=51\.5072/.test(x.url); }).pop();
check('auto with no phone data: no fahrenheit (locale-less test)', !/fahrenheit/.test(cReq.url), cReq.url);
sent = [];
tt.onPhoneUnits({ instances: [{ instanceId: 'units', properties: {
  temperature: { shortText: { text: '°F' } }, locale: { shortText: { text: 'en-US' } } } }] });
var phoneOpts = sent.filter(function (x) { return x.OPTIONS !== undefined; })[0];
check('phone °F + en-US -> F and MM/DD bits sent', phoneOpts && (phoneOpts.OPTIONS & 0x4) && (phoneOpts.OPTIONS & 0x8), JSON.stringify(phoneOpts));
sent = [];
cReq.answer({ current: { temperature_2m: 10, is_day: 1 } });
check('°C reply after the switch to °F dropped', sent.length === 0, JSON.stringify(sent));
tt.onPhoneUnits({ instances: [{ instanceId: 'units', properties: {
  temperature: { shortText: { text: '°C' } }, locale: { shortText: { text: 'cs-CZ' } } } }] });
check('phone °C + cs-CZ -> neither bit', (tt.optionsBits() & 0xC) === 0, tt.optionsBits());
// A °F reply still in flight after °F -> °C -> °F is dropped (asked under an older unit).
var fset = copy(next); fset.units = { clock: '24', temp: 'F', date: 'DM' };
ask({ type: 'set', settings: fset });
var oldF = xhrs.filter(function (x) { return /latitude=51\.5072/.test(x.url) && /fahrenheit/.test(x.url); }).pop();
var cset = copy(fset); cset.units.temp = 'C'; ask({ type: 'set', settings: cset });
ask({ type: 'set', settings: fset });
sent = [];
oldF.answer({ current: { temperature_2m: 99, is_day: 1 } });
check('reply from before a unit round trip dropped', sent.length === 0, JSON.stringify(sent));
var newF = xhrs.filter(function (x) { return /latitude=51\.5072/.test(x.url) && /fahrenheit/.test(x.url); }).pop();
newF.answer({ current: { temperature_2m: 70, is_day: 1 } });
check('temperature carries OPTIONS with the °F bit', sent.length === 1 && (sent[0].OPTIONS & 0x4) && rd16(sent[0].ZROWS, 8 + 11) === 70,
  JSON.stringify(sent));
check('info.phone is what auto gives, not the saved override', ask({ type: 'get' }).info.phone.fahrenheit === false);
check('malformed phone data ignored', (function () { tt.onPhoneUnits({}); tt.onPhoneUnits(null); return true; })());

// ---- format 4: presets ----
// A fresh start of the phone code over the given storage (as after an app update).
function restart(st) {
  Object.keys(store).forEach(function (k) { delete store[k]; });
  Object.keys(st).forEach(function (k) { store[k] = st[k]; });
  delete require.cache[require.resolve('../src/pkjs/index.js')];
  return require('../src/pkjs/index.js');
}
var v3face = copy(tt.BASE); v3face.badge = { icon: '', text: 'V3' };   // a face in the editor's shape
function doc(presets, active, format) { return JSON.stringify({ format: format || 1, active: active, presets: presets.map(function (p) { return { id: p[0], name: p[1], face: S.toRows(p[2]) }; }) }); }
var t2 = restart({ tt_doc: '{"format":4}', tt_settings: '{}', tt_backup: 'x', tt_settings_v3: '{}' });
var g = ask({ type: 'get' }).info;
check('a fresh start: one preset with the base, nothing stored yet, old development keys cleared',
  g.presets.length === 1 && g.saved === false && g.settings.layout === tt.BASE.layout &&
  S.OLD_KEYS.every(function (k) { return store[k] === undefined; }) && store[S.DOC_KEY] === undefined);
t2 = restart({ tt_data: doc([['p1', 'Mine', v3face]], 'p1') });
var firstID = 'p1';
g = ask({ type: 'get' }).info;
check('a stored document loads its preset', g.active === 'p1' && g.settings.badge.text === 'V3' && g.saved === true);

// new, switch, rename, delete
var draft = copy(v3face); draft.badge = { icon: '', text: 'TRV' }; draft.layout = 'HTTLZZKH';
sent = [];
r = ask({ type: 'preset', op: 'new', name: 'Travel', settings: draft });
var d5 = JSON.parse(store[S.DOC_KEY]);
check('new preset from the draft, now active and sent', r.ok && r.info.presets.length === 2 && r.info.presets[1].name === 'Travel' &&
  d5.active === r.info.active && r.info.settings.badge.text === 'TRV' && sent.some(function (x) { return x.BADGE_TEXT === 'TRV'; }) &&
  storedFace().badge.text === 'TRV');
var travelID = r.info.active;
sent = [];
r = ask({ type: 'preset', op: 'switch', id: firstID });
check('switch: the other face is active and sent', r.ok && r.info.active === firstID && r.info.settings.badge.text === 'V3' &&
  sent.some(function (x) { return x.BADGE_TEXT === 'V3'; }));
r = ask({ type: 'set', settings: (function () { var f = copy(r.info.settings); f.badge = { icon: '', text: 'HOM' }; return f; })() });
var d6 = JSON.parse(store[S.DOC_KEY]);
check('set changes only the active preset', r.ok && d6.presets[0].face.badge.text === 'HOM' && d6.presets[1].face.badge.text === 'TRV');
check('rename', ask({ type: 'preset', op: 'rename', id: travelID, name: 'Away' }).info.presets[1].name === 'Away');
check('bad names refused', ['', ' x', 'x'.repeat(25), 'a\nb', 5].every(function (n) { return ask({ type: 'preset', op: 'rename', id: travelID, name: n }).ok === false; }));
check('unknown preset refused', ask({ type: 'preset', op: 'switch', id: 'nope' }).ok === false && ask({ type: 'preset', op: 'switch', id: 'constructor' }).ok === false);
check('an invalid draft is not stored as a preset', ask({ type: 'preset', op: 'new', name: 'Bad', settings: { layout: 'XX' } }).ok === false &&
  JSON.parse(store[S.DOC_KEY]).presets.length === 2);
r = ask({ type: 'preset', op: 'delete', id: firstID });
check('delete the active one: the next is active', r.ok && r.info.presets.length === 1 && r.info.active === travelID && r.info.settings.badge.text === 'TRV');
check('the last preset stays', ask({ type: 'preset', op: 'delete', id: travelID }).ok === false);
for (var pn = 2; pn <= S.MAX_PRESETS; pn++) ask({ type: 'preset', op: 'new', name: 'P' + pn, settings: draft });
check('at most ' + S.MAX_PRESETS + ' presets', ask({ type: 'get' }).info.presets.length === S.MAX_PRESETS &&
  ask({ type: 'preset', op: 'new', name: 'More', settings: draft }).ok === false);

// unknown fields survive a save; a bad part is repaired, not the whole face
var doc7 = { format: 1, active: 'pa', extra: { keep: 1 }, presets: [
  { id: 'pa', name: 'A', note: 'mine', face: S.toRows((function () { var f = copy(v3face); f.future = [1, 2]; f.badge = { icon: 'nope', text: 'A' }; return f; })()) }] };
t2 = restart({ tt_data: JSON.stringify(doc7) });
g = ask({ type: 'get' }).info;
check('a bad part takes the base, the rest stays, and the page is told', g.repaired.join() === 'badge' && g.settings.badge.text === tt.BASE.badge.text &&
  g.settings.layout === v3face.layout);
check('the stored document is untouched until a save', store[S.DOC_KEY] === JSON.stringify(doc7));
r = ask({ type: 'set', settings: g.settings });
var d8 = JSON.parse(store[S.DOC_KEY]);
check('unknown fields kept by a save (document, preset, face)', r.ok && d8.extra.keep === 1 && d8.presets[0].note === 'mine' &&
  JSON.stringify(d8.presets[0].face.future) === '[1,2]');
check('the repaired document is backed up once', store[S.BACKUP_KEY] === JSON.stringify(doc7));

// a newer format is shown, never written
var doc9 = { format: 2, active: 'pa', presets: [{ id: 'pa', name: 'A', face: S.toRows(v3face) }] };
t2 = restart({ tt_data: JSON.stringify(doc9) });
g = ask({ type: 'get' }).info;
check('newer format: read only, its face shows', g.readOnly === true && g.settings.badge.text === 'V3');
check('newer format: no save, reset or preset change', ask({ type: 'set', settings: g.settings }).ok === false &&
  ask({ type: 'reset' }).ok === false && ask({ type: 'preset', op: 'new', name: 'X', settings: g.settings }).ok === false &&
  store[S.DOC_KEY] === JSON.stringify(doc9));
// broken JSON: kept aside, the base shows
t2 = restart({ tt_data: '{broken' });
g = ask({ type: 'get' }).info;
check('broken document: backed up, base shown', store[S.BACKUP_KEY] === '{broken' && g.settings.layout === tt.BASE.layout && g.presets.length === 1);

// a stale page cannot save over another preset
t2 = restart({ tt_data: doc([['pa', 'A', v3face], ['pb', 'B', v3face]], 'pa') });
g = ask({ type: 'get' }).info;
ask({ type: 'preset', op: 'switch', id: 'pb' });
var keepDoc = store[S.DOC_KEY];
check('save naming another preset is refused', ask({ type: 'set', settings: g.settings, preset: 'pa' }).ok === false &&
  ask({ type: 'reset', preset: 'pa' }).ok === false && store[S.DOC_KEY] === keepDoc);
// a failed write changes nothing
var realSet = localStorage.setItem;
localStorage.setItem = function () { throw new Error('full'); };
r = ask({ type: 'preset', op: 'new', name: 'C', settings: g.settings });
localStorage.setItem = realSet;
g = ask({ type: 'get' }).info;
check('failed write: no preset added, active unchanged', r.ok === false && g.presets.length === 2 && g.active === 'pb' && store[S.DOC_KEY] === keepDoc);
// a repaired preset list is backed up before it is overwritten
var doc11 = doc([['pa', 'A', v3face], ['pa', 'Twin', v3face]], 'pa');
t2 = restart({ tt_data: doc11 });
ask({ type: 'preset', op: 'rename', id: 'pa', name: 'AA' });
check('a twin preset left out: the old document is backed up', store[S.BACKUP_KEY] === doc11);
// unknown colour fields stay; the older key gets colours an older version knows
var f12 = copy(v3face); f12.colors = { bg: 'darkgreen', accent: 'lime', mode: 'fixed', allAccent: false, future: 'x' };
t2 = restart({ tt_data: doc([['pa', 'A', f12]], 'pa') });
ask({ type: 'preset', op: 'rename', id: 'pa', name: 'B' });
var d12 = JSON.parse(store[S.DOC_KEY]);
check('unknown colour field kept', d12.presets[0].face.colors.future === 'x' && d12.presets[0].face.colors.bg === 'darkgreen');
// Every row can be a slot row: a small Main Clock and 7 slot rows
var seven = copy(v3face); seven.layout = 'MHHHHHHH'; seven.timeRows = []; seven.weatherRows = [];
seven.slotRows = [['day', 'badge', 'date'], ['heartRate', 'status', 'battery'], ['steps', 'distance'], ['sleep', 'calories'], ['month'], ['year'], ['week']];
sent = [];
r = ask({ type: 'set', settings: seven, preset: ask({ type: 'get' }).info.active });
var rows7 = sent.filter(function (d) { return d.ROWS; })[0];
check('7 slot rows accepted and sent', r.ok && rows7 && rows7.ROWS[0] === 7 && rows7.ROWS.length === 22 && rows7.LAYOUT === 'MHHHHHHH', JSON.stringify(r.errors || rows7));
check('8 slot rows refused (the Main Clock needs one)', ask({ type: 'set', settings: (function () { var b = copy(seven); b.layout = 'HHHHHHHH'; b.slotRows.push(['dayNum']); return b; })() }).ok === false);

// Stored faces are rows of items
t2 = restart({ tt_data: doc([['pa', 'A', v3face]], 'pa') });
g = ask({ type: 'get' }).info;
ask({ type: 'set', settings: g.settings, preset: 'pa' });
var sf = JSON.parse(store[S.DOC_KEY]).presets[0].face;
check('stored as rows: version 1, no layout letters', sf.version === 1 && Array.isArray(sf.rows) && sf.layout === undefined && sf.timeRows === undefined &&
  sf.rows.length === 7 && sf.rows[1].items[0].type === 'clock' && sf.rows[1].items[0].size === 'large', JSON.stringify(sf.rows));
var w0 = copy(g.settings); w0.timeRows[0].note = 'kept';
var back = S.fromRows(S.toRows(w0));
check('rows round trip: the same face, a time row keeps its own fields', back.dropped.length === 0 && back.face.layout === w0.layout &&
  JSON.stringify(back.face.timeRows) === JSON.stringify(w0.timeRows) && JSON.stringify(back.face.slotRows) === JSON.stringify(w0.slotRows) &&
  JSON.stringify(back.face.main) === JSON.stringify(w0.main));
var odd = S.toRows(w0); odd.rows[2] = { items: [{ type: 'radar' }] };
var lf = S.loadFace(odd, tt.TZ_KNOWN, tt.BADGE_ICONS, tt.BASE);
check('an unknown complication: an empty row, reported', lf.face && lf.face.layout.charAt(3) === 'E' && lf.repaired.indexOf('layout') >= 0, JSON.stringify(lf.face && lf.face.layout));
var mixed = S.toRows(w0); mixed.rows[0] = { items: ['day', { type: 'clock', size: 'small' }] };
check('a clock beside items is not placed', S.fromRows(mixed).dropped.length === 1);
var cmp = S.toRows(w0); cmp.rows[0] = { items: [{ type: 'time', code: 'BER', tz: 'Europe/Berlin', city: null }, { type: 'placeWeather', code: 'OSL', tz: 'Europe/Oslo', city: { name: 'Oslo', lat: 59.9, lon: 10.7 } }, { type: 'meeting' }] };
var cf = S.fromRows(cmp).face;
check('compact forms beside other items: zone, place, meeting', JSON.stringify(cf.slotRows[0]) === '["zone1","place1","meeting"]' &&
  cf.zoneItems[0].code === 'BER' && cf.placeItems[0].code === 'OSL' && JSON.stringify(S.toRows(S.withDefaults(cf)).rows[0].items.map(function (x) { return x.type; })) === '["time","placeWeather","meeting"]');
var ex = ask({ type: 'export', settings: g.settings });
check('export gives the rows', ex.ok && ex.face.version === 1 && Array.isArray(ex.face.rows));
var im = ask({ type: 'import', settings: ex.face });
check('import turns rows into the editor shape', im.ok && im.settings.layout === g.settings.layout && im.settings.timeRows.length === g.settings.timeRows.length);
check('import refuses a newer version', ask({ type: 'import', settings: { version: 9, rows: [] } }).ok === false);

// an imported countdown keeps its instant; an unknown row alone does not reset the layout
var cdFace = copy(g.settings); cdFace.countdown = { label: 'TRP', at: '2026-12-12T09:30', utc: Date.UTC(2026, 11, 12, 9, 30) / 1000 - 9 * 3600 };   // Tokyo
ask({ type: 'set', settings: cdFace, preset: ask({ type: 'get' }).info.active });
check('a countdown with its instant keeps it (exported in Tokyo, saved here)', storedFace().countdown.utc === Date.UTC(2026, 11, 12, 0, 30) / 1000);
check('an instant that does not match its date is refused', ask({ type: 'set', settings: (function () { var b = copy(cdFace); b.countdown.utc = 1; return b; })() }).ok === false);
var odd2 = S.toRows(g.settings); odd2.rows[2] = { items: [{ type: 'radar' }] }; odd2.units = { clock: '25', temp: 'C', date: 'DM' };
var lf2 = S.loadFace(odd2, tt.TZ_KNOWN, tt.BADGE_ICONS, tt.BASE);
check('an unknown row plus another bad field: only that field takes its default', lf2.face && lf2.face.layout.charAt(3) === 'E' &&
  lf2.face.layout.slice(0, 3) === g.settings.layout.slice(0, 3) && lf2.face.units.clock === tt.BASE.units.clock && lf2.repaired.indexOf('units') >= 0, JSON.stringify(lf2.repaired));

// compact forms reach the watch: zone3 -> SZONES up to 3, place1 -> the WROWS row after the full-width ones
var cp = copy(g.settings); cp.layout = 'HTTWZZKH'; cp.weatherRows = [{ code: 'OSL', tz: 'Europe/Oslo', city: { name: 'Oslo', lat: 59.9, lon: 10.7 } }];
cp.slotRows = [['zone3', 'place1', 'meeting'], ['heartRate', 'status', 'battery']];
sent = [];
r = ask({ type: 'set', settings: cp, preset: ask({ type: 'get' }).info.active });
var cpd = sent.filter(function (d) { return d.ROWS; })[0];
var P1 = S.ITEMS.indexOf('place1') + 1;
check('compact items sent: zone3, place weather after the full row, meeting', r.ok && cpd &&
  JSON.stringify(cpd.ROWS.slice(0, 4)) === JSON.stringify([2, S.ITEMS.indexOf('zone3') + 1, P1 + 1, S.ITEMS.indexOf('meeting') + 1]) &&
  cpd.SZONES[0] === 3 && cpd.WROWS[0] === 2, JSON.stringify(r.errors || [cpd && cpd.ROWS, cpd && cpd.SZONES && cpd.SZONES[0], cpd && cpd.WROWS && cpd.WROWS[0]]));
check('place weather, full and compact, at most 4', ask({ type: 'set', settings: (function () { var b = copy(cp); b.slotRows = [['place1', 'place2', 'place3'], ['place4', 'battery']]; return b; })() }).ok === false);
sent = [];
r = ask({ type: 'set', settings: (function () { var b = copy(cp); b.slotRows = [['place4', 'battery'], ['heartRate', 'status']]; return b; })(), preset: ask({ type: 'get' }).info.active });
var gp = sent.filter(function (d) { return d.ROWS; })[0];
check('a compact place by a high number takes the next WROWS row', r.ok && gp && gp.WROWS[0] === 2 && gp.ROWS[1] === P1 + 1, JSON.stringify(r.errors || gp && gp.ROWS));
var hid = copy(cp); hid.zoneItems[0] = { code: 'BER', tz: 'Europe/Berlin', city: { name: 'Berlin', lat: 52.52, lon: 13.405 } };
hid.zoneItems[1] = { code: 'DUB', tz: 'Europe/Dublin', city: { name: 'Dublin', lat: 53.35, lon: -6.26 } };
hid.slotRows = [['zone2', 'battery'], ['heartRate', 'status']];
ask({ type: 'set', settings: hid, preset: ask({ type: 'get' }).info.active });
var hq = xhrs.filter(function (x) { return /timezone=auto/.test(x.url); }).pop().url;
check('weather asked only for places on the face (zone2 yes, hidden zone1 no)', /53\.35/.test(hq) && !/52\.52/.test(hq), hq);

// a compact time alone in a row becomes a full time row with its defaults (not a broken layout)
var lone = S.toRows(g.settings); lone.rows[0] = { items: [{ type: 'time', code: 'BER', tz: 'Europe/Berlin', city: null }] };
var lz = S.loadFace(lone, tt.TZ_KNOWN, tt.BADGE_ICONS, tt.BASE);
check('a lone compact time loads as a time row', lz.face.layout.charAt(0) === 'Z' && lz.face.timeRows[0].code === 'BER' && lz.repaired.length === 0, JSON.stringify(lz.repaired));
// a dropped row does not use up a place number
var drp = S.toRows(g.settings);
drp.rows[0] = { items: [{ type: 'placeWeather', code: 'AAA', tz: 'UTC', city: { name: 'A', lat: 1, lon: 1 } }, { type: 'radar' }] };
drp.rows[6] = { items: [{ type: 'placeWeather', code: 'BBB', tz: 'UTC', city: { name: 'B', lat: 2, lon: 2 } }, 'battery'] };
var dr = S.fromRows(drp).face;
check('a dropped row takes no place number', dr.layout.charAt(0) === 'E' && JSON.stringify(dr.slotRows[dr.slotRows.length - 1]) === '["place1","battery"]' && dr.placeItems[0].code === 'BBB');
// weather here's compact form
var wh = S.toRows(g.settings); wh.rows[0] = { items: [{ type: 'weatherHere' }, 'battery'] };
check('weather here beside other items: its compact form', JSON.stringify(S.fromRows(wh).face.slotRows[0]) === '["weatherHere","battery"]');

// alone in a row the compact weather here and meeting time stay items, beside the full rows
var two = copy(g.settings); two.slotRows = [['weatherHere'], ['meeting']];
var tr = S.fromRows(S.toRows(two)).face;
check('lone weather here and meeting stay items through save and reload', tr.layout === two.layout && JSON.stringify(tr.slotRows) === '[["weatherHere"],["meeting"]]', JSON.stringify([tr.layout, tr.slotRows]));

// the colon and heart rate options reach the watch as OPTIONS bits; settings without them get them off
var co = copy(g.settings); co.colonAccent = true; co.colonBlink = true; co.textLabels = ['heartRate', 'rain'];
sent = [];
ask({ type: 'set', settings: co, preset: ask({ type: 'get' }).info.active });
var cob = sent.filter(function (d) { return d.OPTIONS !== undefined; })[0];
check('colon accent, blink, and letters for heart rate and rain', cob && (cob.OPTIONS & 0x200000) && (cob.OPTIONS & 0x400000) && (cob.OPTIONS & 0x800000) && (cob.OPTIONS & 0x2000000) && !(cob.OPTIONS & 0x1000000), JSON.stringify(cob));
var co2 = copy(g.settings); delete co2.colonAccent; delete co2.colonBlink; delete co2.textLabels;
sent = [];
check('without them: the accent colon (its default), the rest off', ask({ type: 'set', settings: co2, preset: ask({ type: 'get' }).info.active }).ok &&
  (sent.filter(function (d) { return d.OPTIONS !== undefined; })[0].OPTIONS & 0x7E00000) === CA);
check('letters only for known kinds', ask({ type: 'set', settings: (function () { var b = copy(co); b.textLabels = ['badge']; return b; })() }).ok === false);
check('colon options must be on or off', ask({ type: 'set', settings: (function () { var b = copy(co); b.colonBlink = 'yes'; return b; })() }).ok === false);

// The phone's calendar: the source's events become the one on now, the next one, tomorrow's all-day
var T = Date.UTC(2026, 11, 1, 3, 0) / 1000;   // 12:00 in Tokyo
function ev(name, start, end, allDay, cal) {
  var p = { name: { shortText: { text: name } }, starts_at: { timestamp: { value: start } }, ends_at: { timestamp: { value: end } }, all_day: { boolean: { value: !!allDay } } };
  if (cal) p.calendar = { shortText: { text: cal } };
  return { instanceId: name, properties: p };
}
var evs = tt.calendarEvents({ instances: [ev('Lunch with Sam', T + 3600, T + 7200), ev('Café review', T - 600, T + 1200),
  (function () {   // an all-day event on tomorrow's date here, kept at UTC midnight as the calendar does
    var l = new Date(T * 1000), u = Date.UTC(l.getFullYear(), l.getMonth(), l.getDate() + 1) / 1000;
    return ev('Holiday', u, u + 86400, true);
  })(), ev('Later', T + 9000, T + 9900)] });
var pk = tt.calendarPicks(evs, T * 1000);
check('phone calendar: on now, next, tomorrow all-day', pk.cur.title === 'Cafe review' && pk.next.title === 'Lunch with Sam' && pk.tmr && pk.tmr.title === 'Holiday',
  JSON.stringify(pk));
check('plain text for the watch font', tt.plain('ゆうき  café\nnight', 39) === '? cafe night');
var nd = tt.notificationDict({ instances: [{ properties: { app: { shortText: { text: 'LINE' } }, name: { shortText: { text: 'Sam: lunch?' } } } }, { properties: {} }] });
check('notifications: count, newest app and title', nd.NOTIF_COUNT === 2 && nd.NOTIF_APP === 'LINE' && nd.NOTIF_TITLE === 'Sam: lunch?');
check('no notifications: 0 and blank', JSON.stringify(tt.notificationDict({ instances: [] })) === '{"NOTIF_COUNT":0,"NOTIF_APP":"","NOTIF_TITLE":""}');
// subscribed only while the face shows them
var subs = [];
Pebble.subscribeToSource = function (o) { var sub = { o: o, live: true, unsubscribe: function () { sub.live = false; } }; subs.push(sub); return sub; };
var withN = copy(g.settings); withN.layout = withN.layout.replace('K', 'N'); withN.calendarSource = 'phone'; withN.text = 'HELLO';
sent = [];
r = ask({ type: 'set', settings: withN, preset: ask({ type: 'get' }).info.active });
var live = subs.filter(function (x) { return x.live; }).map(function (x) { return x.o.category; });
check('notifications row on: subscribed; meeting gone: calendar not', r.ok && live.indexOf('notifications') >= 0 && live.indexOf('calendar') < 0, JSON.stringify(r.errors || live));
check('the text reaches the watch', sent.some(function (d) { return d.TEXT === 'HELLO'; }));
var nsub = subs.filter(function (x) { return x.o.category === 'notifications' && x.live; })[0];
sent = []; nsub.o.onData({ instances: [{ properties: { app: { shortText: { text: 'Mail' } }, name: { shortText: { text: 'Invoice' } } } }] });
check('a notification update is sent', sent.some(function (d) { return d.NOTIF_COUNT === 1 && d.NOTIF_APP === 'Mail'; }));
var withK = copy(withN); withK.layout = g.settings.layout; withK.calendarSource = 'phone';
r = ask({ type: 'set', settings: withK, preset: ask({ type: 'get' }).info.active });
live = subs.filter(function (x) { return x.live; }).map(function (x) { return x.o.category; });
check('meeting back from the phone: calendar subscribed, notifications let go', r.ok && live.indexOf('calendar') >= 0 && live.indexOf('notifications') < 0, JSON.stringify(live));
var csub = subs.filter(function (x) { return x.o.category === 'calendar' && x.live; })[0];
sent = []; csub.o.onData({ instances: [ev('Standup', Math.floor(Date.now() / 1000) + 600, Math.floor(Date.now() / 1000) + 1500)] });
check('a calendar update is sent as the next meeting', sent.some(function (d) { return d.NXT_TITLE === 'Standup'; }));
check('text: plain characters, up to 24', ask({ type: 'set', settings: (function () { var b = copy(withK); b.text = 'x'.repeat(25); return b; })() }).ok === false &&
  ask({ type: 'set', settings: (function () { var b = copy(withK); b.text = 'café'; return b; })() }).ok === false);
// refused notifications permission: the row clears (not the last title)
var withN2 = copy(withK); withN2.layout = withN2.layout.replace('K', 'N');
ask({ type: 'set', settings: withN2, preset: ask({ type: 'get' }).info.active });
var ns2 = subs.filter(function (x) { return x.o.category === 'notifications' && x.live; })[0];
sent = []; ns2.o.onError({ code: 'PERMISSION_DENIED', message: 'no' });
check('notifications refused: -- on the watch', sent.some(function (d) { return d.NOTIF_COUNT === -2 && d.NOTIF_TITLE === ''; }));
// automatic source: this build's server when it has one (the tests run with config.js when present)
var hasServer = ask({ type: 'get' }).info.calendarServer;
var calConf = {}; try { calConf = require('../src/pkjs/config'); } catch (e) { calConf = {}; }
check('a config.js with URL and token turns the server calendar on', hasServer === !!(calConf.CAL_URL && calConf.CAL_TOKEN));
var auto2 = copy(withK); auto2.calendarSource = 'auto';
var before2 = xhrs.length;
ask({ type: 'set', settings: auto2, preset: ask({ type: 'get' }).info.active });
var calReqs = xhrs.slice(before2).filter(function (x) { return !/open-meteo/.test(x.url); });
if (hasServer) {   // the token goes as a Bearer header
  var calToken = require('../src/pkjs/config').CAL_TOKEN;
  check('server calendar: the token as a Bearer header', calReqs.length === 1 && calReqs[0].headers.Authorization === 'Bearer ' + calToken);   // never prints the token
}
check('auto: the server when this build has one, else the phone', hasServer ? calReqs.length === 1 : subs.some(function (x) { return x.o.category === 'calendar' && x.live; }), calReqs.length + ' requests');   // (no URLs: they could carry a token)
if (hasServer) {   // switching to the phone drops the server's late reply
  var phone2 = copy(auto2); phone2.calendarSource = 'phone';
  ask({ type: 'set', settings: phone2, preset: ask({ type: 'get' }).info.active });
  sent = []; calReqs[0].answer({ next: { start: 1, end: 2, title: 'OLD' } });
  check('a late server reply after switching to the phone is dropped', !sent.some(function (d) { return d.NXT_TITLE === 'OLD'; }));
  // server -> phone -> server: the first request's reply, coming last, is still dropped
  var b3 = xhrs.length;
  ask({ type: 'set', settings: auto2, preset: ask({ type: 'get' }).info.active });
  var newReq = xhrs.slice(b3).filter(function (x) { return !/open-meteo/.test(x.url); })[0];
  sent = []; newReq.answer({ next: { start: 5, end: 6, title: 'NEW' } }); calReqs[0].answer({ next: { start: 1, end: 2, title: 'OLD' } });
  check('back on the server: only the new request counts', sent.some(function (d) { return d.NXT_TITLE === 'NEW'; }) && !sent.some(function (d) { return d.NXT_TITLE === 'OLD'; }));
  // a refused token (401) is logged, not shown as an empty calendar
  var b4 = xhrs.length;
  ask({ type: 'set', settings: auto2, preset: ask({ type: 'get' }).info.active });
  var refused = xhrs.slice(b4).filter(function (x) { return !/open-meteo/.test(x.url); })[0];
  sent = []; refused.status = 401; refused.answer({ error: 'unauthorized' });
  check('a refused calendar request sends nothing to the watch', !sent.some(function (d) { return 'NXT_TITLE' in d; }));
}
delete Pebble.subscribeToSource;

// left-out colours of other backgrounds are kept with the preset
var sb = copy(g.settings); sb.colors = { bg: 'black', accent: 'red', mode: 'hourly', skip: ['red'], skipBy: { white: ['jade'] } };
ask({ type: 'set', settings: sb, preset: ask({ type: 'get' }).info.active });
check('left-out colours per background are saved', JSON.stringify(storedFace().colors.skipBy) === '{"white":["jade"]}' && storedFace().colors.skip[0] === 'red', JSON.stringify(storedFace().colors));

var bad = S.toRows(g.settings); bad.colors = { bg: 'white', accent: 'red', mode: 'hourly', skipBy: { black: 'red', royal: ['yellow', 'nope'] } };
var bl = S.loadFace(bad, tt.TZ_KNOWN, tt.BADGE_ICONS, tt.BASE);
check('a malformed left-out list is dropped, the theme and the good lists stay', bl.face.colors.bg === 'white' && bl.face.colors.mode === 'hourly' &&
  JSON.stringify(bl.face.colors.skipBy) === '{"royal":["yellow"]}' && bl.repaired.indexOf('colors') < 0, JSON.stringify([bl.face.colors, bl.repaired]));

// The watch's item ids are the position in ITEMS (main.c IT_*): append only, never reorder.
check('item ids pinned', S.ITEMS.join() === ['heartRate', 'steps', 'distance', 'calories', 'sleep', 'battery', 'status',
  'activeTime', 'heartRateAvg', 'heartRateRange', 'deepSleep', 'stepsTypical', 'day', 'badge', 'date',
  'dayLong', 'month', 'monthLong', 'dayNum', 'week', 'year', 'fullDate', 'isoDate', 'weatherIcon', 'weatherCond', 'temperature',
  'sun', 'rain', 'hiLo', 'aqi', 'zone1', 'zone2', 'countdown', 'stepsGoal', 'stepsLeft',
  'zone3', 'zone4', 'zone5', 'zone6', 'place1', 'place2', 'place3', 'place4', 'meeting', 'weatherHere', 'notifications', 'text'].join());

// The meeting warning: minutes before it starts, sent as MEET_LEAD (0: none).
var ml = copy(next); ml.meetingLead = 30; sent = [];
var mlR = ask({ type: 'set', settings: ml, preset: ask({ type: 'get' }).info.active });
check('meeting warning 30 min sent', mlR.ok && sent.some(function (d) { return d.MEET_LEAD === 30; }), JSON.stringify(mlR));
var ml2 = copy(next); ml2.meetingLead = 7;
check('meeting warning: only the offered choices', S.validate(ml2, tt.TZ_KNOWN, tt.BADGE_ICONS).length > 0);
var ml3 = copy(next); delete ml3.meetingLead; sent = [];
ask({ type: 'set', settings: ml3, preset: ask({ type: 'get' }).info.active });
check('meeting warning defaults to 15 min', sent.some(function (d) { return d.MEET_LEAD === 15; }));
ask({ type: 'set', settings: next, preset: ask({ type: 'get' }).info.active });

// The face message reaches the watch whole: the largest one must fit its 768-byte inbox
// (main.c app_message_open). AppMessage: 1 byte header, each tuple 7 bytes plus its data.
function dictBytes(d) {
  return 1 + Object.keys(d).reduce(function (n, k) {
    var v = d[k];
    return n + 7 + (typeof v === 'string' ? Buffer.byteLength(v) + 1 : Array.isArray(v) ? v.length : 4);
  }, 0);
}
// the densest face: home clock, five time rows, four compact places and a compact time, the longest texts
var big = copy(small7); big.layout = 'MZZZZZHH'; big.timeRows = small7.timeRows.slice(0, 5).map(function (r) { var c = copy(r); c.code = r.code + r.code + r.code; return c; });   // 3-letter codes
big.slotRows = [['place1', 'place2', 'place3'], ['place4', 'zone6']]; big.main = copy(homeMode.main);
big.badge = { icon: 'heart', text: longB.badge.text }; big.text = 'ABCDEFGHIJKLMNOPQRSTUVWX';
big.countdown = { label: 'NYE', at: '2027-01-01T00:00' };
sent = [];
var bigR = ask({ type: 'set', settings: big, preset: ask({ type: 'get' }).info.active });
var bigFace = sent.filter(function (d) { return d.LAYOUT !== undefined; })[0];
check('largest face message fits the watch inbox', bigR.ok && bigFace && dictBytes(bigFace) <= 768 && dictBytes(bigFace) > 450,
  bigFace ? dictBytes(bigFace) + ' bytes' : JSON.stringify(bigR));
ask({ type: 'set', settings: next, preset: ask({ type: 'get' }).info.active });

// A face without the weather here asks for no location, so no coordinates leave the phone.
var noWx = copy(ask({ type: 'get' }).info.settings);
noWx.layout = 'TTHHHHHH';
noWx.timeRows = []; noWx.weatherRows = [];
noWx.slotRows = [['steps'], ['battery'], ['date'], ['day'], ['distance'], ['calories']];
noWx.colors = copy(noWx.colors); noWx.colors.mode = 'fixed';
geoCalls = 0;
var noWxR = ask({ type: 'set', settings: noWx, preset: ask({ type: 'get' }).info.active });
check('a face without local weather asks for no location', noWxR.ok && geoCalls === 0, JSON.stringify(noWxR.errors) + ' ' + geoCalls);
var wxFace = copy(noWx); wxFace.slotRows = [['steps'], ['battery'], ['date'], ['day'], ['distance'], ['temperature']];
ask({ type: 'set', settings: wxFace, preset: ask({ type: 'get' }).info.active });
check('a temperature item asks for the location', geoCalls === 1, String(geoCalls));

// The Glance length goes out in seconds.
var gl = copy(next); gl.glance = copy(gl.glance); gl.glance.minutes = 0.25;
sent = []; var glR = ask({ type: 'set', settings: gl, preset: ask({ type: 'get' }).info.active });
check('a 15 second Glance reaches the watch', glR.ok && sent.some(function (d) { return d.GLANCE_LEN === 15; }) && reload(gl).glance.minutes === 0.25, JSON.stringify(glR.errors));

// The health items' redraw pace: auto by default, 10 s or a minute when chosen, nothing else.
check('health updates are auto by default', next.refresh.health === 0 && sent.some(function (d) { return d.HEALTH_EVERY === 0; }), JSON.stringify(next.refresh));
var hu = copy(gl); hu.refresh = copy(hu.refresh); hu.refresh.health = 10;
sent = []; var huR = ask({ type: 'set', settings: hu, preset: ask({ type: 'get' }).info.active });
check('health every 10 s reaches the watch', huR.ok && sent.some(function (d) { return d.HEALTH_EVERY === 10; }) && reload(hu).refresh.health === 10, JSON.stringify(huR.errors));
var huBad = copy(hu); huBad.refresh.health = 30;
var hm = copy(hu); hm.refresh.health = 60;
sent = []; var hmR = ask({ type: 'set', settings: hm, preset: ask({ type: 'get' }).info.active });
check('health every minute reaches the watch', hmR.ok && sent.some(function (d) { return d.HEALTH_EVERY === 60; }) && reload(hm).refresh.health === 60, JSON.stringify(hmR.errors));
check('health every 30 s is refused', ask({ type: 'set', settings: huBad }).ok === false);
var huOld = copy(hu); delete huOld.refresh.health;
check('a face from before the setting gets auto', reload(huOld).refresh.health === 0, JSON.stringify(reload(huOld).refresh));

// The rain warning: level, amount, what is falling already, one buzz per warning.
var rw = copy(next); rw.rainBuzz = true; rw.layout = 'HTTLZZKE'; rw.slotRows = [['day', 'badge', 'date']];
check('rain warning is on at 60 % by default, no buzz', S.OPTION_DEFAULTS.rainWarn === 60 && S.OPTION_DEFAULTS.rainBuzz === false);
var rwR = ask({ type: 'set', settings: rw, preset: ask({ type: 'get' }).info.active });
check('rain warning settings saved', rwR.ok, JSON.stringify(rwR.errors));
function rainAt(min, chances, mm, code, lat) {   // `min` minutes after 10:00; the hours end at 11:00, 12:00, ...
  return require('../src/pkjs/index.js').rainWarning({ latitude: lat || 50, longitude: 14, current: { time: T0 + 36000 + min * 60, weather_code: code || 3 },
    hourly: { time: chances.map(function (_, i) { return T0 + (10 + i) * 3600; }), precipitation_probability: chances, precipitation: mm || chances.map(function () { return 1; }) } });
}
delete store.tt_rain;
check('rain: below the level, no warning', rainAt(15, [90, 10, 59, 20, 90]).at === 0);
check('rain: likely but only drops, no warning', rainAt(15, [0, 10, 90, 20, 0], [1, 1, 0.1, 1, 1]).at === 0);
check('rain: already raining, no warning', rainAt(15, [0, 90, 90, 90, 0], null, 61).at === 0);
var rw1 = rainAt(15, [0, 10, 70, 20, 0]);
check('rain: the hour it starts', rw1.at === T0 + 11 * 3600 && rw1.id > 0, JSON.stringify(rw1));
var rw2 = rainAt(45, [0, 10, 52, 20, 0]);
check('rain: stays down to 50 %, the same warning (one buzz)', rw2.at === rw1.at && rw2.id === rw1.id, JSON.stringify(rw2));
check('rain: gone below 50 %', rainAt(50, [0, 10, 49, 20, 0]).at === 0);
check('rain: back within 3 hours, no second buzz', rainAt(55, [0, 10, 70, 20, 0]).id === rw1.id);
check('rain: another place is a new warning', rainAt(58, [0, 10, 70, 20, 0], null, 3, 35).id > rw1.id);
check('rain: a later warning is a new one', rainAt(300, [0, 0, 0, 0, 0, 0, 90, 0]).id > rw1.id);
before = store[S.DOC_KEY];
refused('an unknown rain level', function (b) { b.rainWarn = 50; }, 'rainWarn');

// Status icons beside the large clock, and DND as an icon.
var si = copy(ask({ type: 'get' }).info.settings); si.seconds = 'glance'; si.clockStatus = true; si.dndIcon = true;
sent = []; var siR = ask({ type: 'set', settings: si, preset: ask({ type: 'get' }).info.active });
var siD = sent.filter(function (x) { return x.OPTIONS !== undefined; })[0];
check('status icons and the DND icon reach the watch', siR.ok && siD && siD.OPTIONS < 0 && (siD.OPTIONS & 0x70) === 0x40, JSON.stringify(siR.errors || siD));
check('both survive storage', reload(si).clockStatus === true && reload(si).dndIcon === true);
var old202 = S.toRows(si); old202.seconds = 'status'; delete old202.clockStatus;
old202 = S.loadFace(old202, tt.TZ_KNOWN, tt.BADGE_ICONS, tt.BASE).face;
check('2.0.2 status choice becomes the switch', old202.seconds === 'glance' && old202.clockStatus === true);

// The item beside the small Main Clock: sent with it, and not with the large one.
var ck = copy(ask({ type: 'get' }).info.settings); ck.clockItem = 'battery';
ck.slotRows = ck.slotRows.map(function (r) { return r.map(function (x) { return x === 'battery' ? 'year' : x; }); });
function clockSent(face) {
  sent = [];
  var r = ask({ type: 'set', settings: face, preset: ask({ type: 'get' }).info.active });
  var d = sent.filter(function (x) { return x.CLOCK_ITEM !== undefined; })[0];
  return r.ok && d ? d.CLOCK_ITEM : JSON.stringify(r.errors || 'not sent');
}
check('no clock item with the large clock', clockSent(ck) === 0, String(clockSent(ck)));
ck.layout = ck.layout.replace('TT', 'ME');
check('clock item with the small clock', clockSent(ck) === S.ITEMS.indexOf('battery') + 1, String(clockSent(ck)));
check('the clock item survives storage', reload(ck).clockItem === 'battery');
var badCk = copy(ck); badCk.clockItem = 'zone1';
var twice = copy(ck); twice.clockItem = twice.slotRows[0][0];
check('the clock item is not in a row too', ask({ type: 'set', settings: twice }).ok === false);
check('a city time is no clock item', ask({ type: 'set', settings: badCk }).ok === false);

// A message the watch already has is not sent again (each one wakes its radio) until an hour
// has passed; a failed one, a changed value, or a fresh start sends it.
(function () {
  var was = Pebble.sendAppMessage, ok = true, n = 0;
  Pebble.sendAppMessage = function (d, good, bad) { n++; if (ok) good(); else bad({}); };
  tt.forgetDelivered();
  tt.sendDict({ NXT_TITLE: 'A', NXT_START: 5 }); tt.sendDict({ NXT_TITLE: 'A', NXT_START: 5 });
  check('an unchanged message is sent once', n === 1, String(n));
  tt.sendDict({ NXT_TITLE: 'B', NXT_START: 5 });
  check('a changed value is sent', n === 2, String(n));
  tt.sendDict({ NXT_START: 5 });
  check('a part the watch already has is not sent', n === 2, String(n));
  ok = false; tt.sendDict({ AQI: 3 }); ok = true; tt.sendDict({ AQI: 3 });
  check('a failed message is sent again', n === 4, String(n));
  var realNow = Date.now; Date.now = function () { return realNow() + 3600001; };
  tt.sendDict({ AQI: 3 }); Date.now = realNow;
  check('an unchanged message goes again after an hour', n === 5, String(n));
  tt.forgetDelivered(); tt.sendDict({ AQI: 3 });
  check('after forgetting, everything is sent again', n === 6, String(n));
  Pebble.sendAppMessage = was; tt.forgetDelivered();
})();

// Failed notification sends back off (1, 2, 4 ... 30 minutes) instead of going every minute.
(function () {
  var was = Pebble.sendAppMessage, n = 0, realNow = Date.now, now = realNow();
  Date.now = function () { return now; };
  Pebble.sendAppMessage = function (d, good, bad) { n++; bad({}); };
  tt.forgetDelivered(); tt.notifTest.reset();
  tt.notifTest.send({ NOTIF_COUNT: 1, NOTIF_APP: 'A', NOTIF_TITLE: 'T' });   // fails: 1
  tt.notifTest.sync();                       // too soon
  now += 60000; tt.notifTest.sync();         // 1 min: retried, fails: 2
  now += 60000; tt.notifTest.sync();         // 1 min of 2: waits
  now += 60000; tt.notifTest.sync();         // 2 min: retried, fails: 3
  check('failed notification sends back off', n === 3, String(n));
  Pebble.sendAppMessage = function (d, good) { n++; good(); };
  now += 4 * 60000; tt.notifTest.sync();     // 4 min: retried, delivered
  now += 60000; tt.notifTest.sync();         // delivered: nothing more
  check('a delivered notification stops the retries', n === 4, String(n));
  Pebble.sendAppMessage = function (d, good, bad) { n++; bad({}); };
  tt.notifTest.send({ NOTIF_COUNT: 2, NOTIF_APP: 'B', NOTIF_TITLE: 'U' });   // fails: 1  (n 5)
  now += 60000; tt.notifTest.sync();                                          // fails: 2  (n 6)
  tt.notifTest.send({ NOTIF_COUNT: 3, NOTIF_APP: 'C', NOTIF_TITLE: 'V' });   // new: fails 1, not 3  (n 7)
  now += 60000; tt.notifTest.sync();                                          // after a minute  (n 8)
  check('a new notification retries after a minute, whatever came before', n === 8, String(n));
  Pebble.sendAppMessage = was; Date.now = realNow; tt.forgetDelivered(); tt.notifTest.reset();
})();

// Low power mode: below 20% by default (old faces too), Off/10/20/30 only, sent to the watch.
check('low power starts at 20%', next.lowPower === 20 && sent.length >= 0, String(next.lowPower));
var lpOld = copy(next); delete lpOld.lowPower;
check('a face from before low power gets 20%', reload(lpOld).lowPower === 20, String(reload(lpOld).lowPower));
var lpOff = copy(next); lpOff.lowPower = 0;
sent = []; var lpR = ask({ type: 'set', settings: lpOff, preset: ask({ type: 'get' }).info.active });
check('low power off reaches the watch', lpR.ok && sent.some(function (d) { return d.LOW_POWER === 0; }) && reload(lpOff).lowPower === 0, JSON.stringify(lpR.errors));
var lpBad = copy(next); lpBad.lowPower = 25;
check('low power at 25% is refused', ask({ type: 'set', settings: lpBad }).ok === false);

// ---- other watch models: the Round 2 (round, an optional 9th row, no heart rate), the Pebble 2 Duo ----
var emeryM = S.model('emery'), roundM = S.model('gabbro'), duoM = S.model('flint');
check('an unknown model is the Time 2', S.model('nope') === emeryM && S.model(undefined) === emeryM);
check('only the Time 2 measures heart rate', emeryM.heartRate && !roundM.heartRate && !duoM.heartRate);
check('9 rows: a valid layout, 10 not', S.layoutOK('HTTLZZKHE') && !S.layoutOK('HTTLZZKHEE') && !S.layoutOK('HTTLZZK'));
var nine = copy(tt.BASE); nine.layout = nine.layout + 'H'; nine.slotRows = nine.slotRows.concat([['sleep']]);
check('a 9-row face passes the checks', S.validate(nine, tt.TZ_KNOWN, tt.BADGE_ICONS).length === 0, JSON.stringify(S.validate(nine, tt.TZ_KNOWN, tt.BADGE_ICONS)));
var onT2 = S.forModel(nine, emeryM);
check('on the Time 2 a 9-row face loses its last row', onT2.layout === tt.BASE.layout && onT2.slotRows.length === tt.BASE.slotRows.length && JSON.stringify(onT2.slotRows) === JSON.stringify(tt.BASE.slotRows), onT2.layout);
check('the round watch keeps all 9', S.forModel(nine, roundM).layout.length === 9);
check('forModel leaves the face itself alone', nine.layout.length === 9);
var clockLast = copy(tt.BASE); clockLast.layout = 'HLZZKHETT';
var cut = S.forModel(clockLast, emeryM);
check('a big Main Clock at the bottom stays: the row above it goes', cut.layout === 'HLZZKHTT' || cut.layout === 'HLZZKETT', cut.layout);
var hrFace = copy(tt.BASE);
var onRound = S.forModel(hrFace, roundM), roundItems = [].concat.apply([], onRound.slotRows);
check('no heart rate items on the round watch', S.HR_ITEMS.every(function (x) { return roundItems.indexOf(x) < 0; }), JSON.stringify(onRound.slotRows));
check('a heart rate item becomes a health item the face does not show yet', roundItems.length === [].concat.apply([], hrFace.slotRows).length &&
  roundItems.filter(function (x, i) { return roundItems.indexOf(x) !== i; }).length === 0, JSON.stringify(onRound.slotRows));
check('the Time 2 keeps heart rate', JSON.stringify(S.forModel(hrFace, emeryM).slotRows) === JSON.stringify(hrFace.slotRows));
var topClock = copy(tt.BASE); topClock.layout = 'TTHLZZKH';
check('on the round watch a big Main Clock at the top moves one row down', S.forModel(topClock, roundM).layout === 'HTTLZZKH' && S.forModel(topClock, emeryM).layout === 'TTHLZZKH');
var botClock = copy(tt.BASE); botClock.layout = 'HLZZKHTT';
check('and one at the bottom one row up', S.forModel(botClock, roundM).layout === 'HLZZKTTH', S.forModel(botClock, roundM).layout);
var allHealth = copy(tt.BASE); allHealth.slotRows = [['heartRate'], ['steps', 'activeTime', 'calories'], ['distance', 'sleep', 'deepSleep'], ['stepsTypical', 'battery']];
var ahItems = [].concat.apply([], S.forModel(allHealth, roundM).slotRows);
check('an emptied row takes an item the face does not show yet, never a second battery', ahItems.filter(function (x) { return x === 'battery'; }).length === 1 && ahItems.filter(function (x, i) { return ahItems.indexOf(x) !== i; }).length === 0, JSON.stringify(ahItems));
var rBase = S.baseFor(tt.BASE, roundM), rShown = S.forModel(rBase, roundM);
check('the round watch starts with 9 rows: the day on top, the battery alone at the bottom',
  rBase.layout === tt.BASE.layout + 'H' && JSON.stringify(rShown.slotRows) === '[["day"],["steps","status"],["battery"]]' &&
  S.validate(rBase, tt.TZ_KNOWN, tt.BADGE_ICONS).length === 0, rBase.layout + ' ' + JSON.stringify(rShown.slotRows));
check('the Time 2 starts with the base as it is', JSON.stringify(S.baseFor(tt.BASE, emeryM)) === JSON.stringify(tt.BASE));
var aloneBatt = copy(tt.BASE); aloneBatt.slotRows = [['day', 'badge', 'date'], ['battery']];
var ab = S.baseFor(aloneBatt, roundM), abItems = [].concat.apply([], ab.slotRows);
check('a battery already alone in its row stays; the extra row takes another item', ab.layout.length === 9 &&
  abItems.filter(function (x) { return x === 'battery'; }).length === 1 && abItems.filter(function (x, i) { return abItems.indexOf(x) !== i; }).length === 0, JSON.stringify(ab.slotRows));
var full = copy(tt.BASE); full.layout = 'HTTHHHHH';
full.slotRows = [['heartRate'], ['steps', 'activeTime', 'calories'], ['distance', 'sleep', 'deepSleep'], ['stepsTypical', 'battery', 'status'],
  ['date', 'day', 'month'], ['week', 'year', 'dayNum'], ['dayLong', 'monthLong', 'isoDate'], ['fullDate', 'sun', 'hiLo'], ['temperature', 'weatherIcon']].slice(0, 6);
full.slotRows[5] = ['week', 'year', 'dayNum', 'dayLong', 'monthLong', 'isoDate', 'fullDate', 'sun', 'hiLo', 'temperature', 'weatherIcon'];   // every free item in use (not a valid row: only the swap is checked)
var fr = S.forModel(full, roundM), frItems = [].concat.apply([], fr.slotRows);
check('a heart rate row with nothing free left becomes an empty slot, never a duplicate', fr.layout === 'ETTHHHHH' && fr.slotRows.length === 5 &&
  frItems.filter(function (x, i) { return frItems.indexOf(x) !== i; }).length === 0, fr.layout + ' ' + JSON.stringify(fr.slotRows));
// Long names on the round watch's top and bottom rows: the watch shortens them when they do not
// fit (slots.c), so the phone sends them as they are, on every model.
var longEdges = copy(nine); longEdges.slotRows[0] = ['dayLong']; longEdges.slotRows[longEdges.slotRows.length - 1] = ['fullDate', 'monthLong'];
var leRound = S.forModel(longEdges, roundM), leT2 = S.forModel(longEdges, emeryM);
check('the round watch gets long names as they are (no short-name swap)', leRound.slotRows[0][0] === 'dayLong' &&
  JSON.stringify(leRound.slotRows[leRound.slotRows.length - 1]) === '["fullDate","monthLong"]', JSON.stringify(leRound.slotRows));
check('and the Time 2 too', leT2.slotRows[0][0] === 'dayLong', JSON.stringify(leT2.slotRows));
// A face saved by 2.1.0 on the round watch (its short names already swapped in) shows unchanged.
var old210 = copy(nine); old210.slotRows[0] = ['day']; old210.slotRows[old210.slotRows.length - 1] = ['date', 'month'];
var o210 = S.forModel(old210, roundM).slotRows;   // heart rate still gives way: no sensor
check('a 2.1.0 round face with short names stays as saved', o210[0][0] === 'day' && JSON.stringify(o210[o210.length - 1]) === '["date","month"]',
  JSON.stringify(o210));
// A face saved on one model and shown on the other, and back: the saved face itself never changes.
var saved = JSON.stringify(longEdges);
S.forModel(S.forModel(longEdges, roundM), emeryM); S.forModel(longEdges, duoM);
check('switching models never changes the saved face', JSON.stringify(longEdges) === saved);
// The phone on a Round 2: the page hears the model, the watch gets the face it can show.
Pebble.getActiveWatchInfo = function () { return { platform: 'gabbro' }; };
listeners.ready();
var rInfo = ask({ type: 'get' }).info;
check('the page hears it is a round watch with room for 9 rows', rInfo.watch && rInfo.watch.round && rInfo.watch.maxSlots === 9 && !rInfo.watch.heartRate);
sent = []; var rSet = ask({ type: 'set', settings: nine, preset: rInfo.active });
var rDict = sent.filter(function (d) { return d.LAYOUT; })[0] || {};
var hrIDs = S.HR_ITEMS.map(function (x) { return S.ITEMS.indexOf(x) + 1; });
check('the round watch gets the 9-row layout', rSet.ok && rDict.LAYOUT === nine.layout, JSON.stringify(rSet.errors) + ' ' + rDict.LAYOUT);
check('and no heart rate item', rDict.ROWS && rDict.ROWS.slice(1).every(function (id) { return hrIDs.indexOf(id) < 0; }), JSON.stringify(rDict.ROWS));
check('the saved face keeps what the page sent', storedFace().layout === nine.layout);
// A face whose round top row holds a long name (2.1.0 sent the short one): the watch now gets the
// long one and shortens it itself only when it does not fit.
var capFace = copy(nine); capFace.slotRows[0] = ['fullDate'];
sent = []; var capSet = ask({ type: 'set', settings: capFace, preset: rInfo.active });
var capRows = (sent.filter(function (d) { return d.ROWS; })[0] || {}).ROWS || [];
check('a long name in the round top row reaches the watch as itself', capSet.ok && capRows.indexOf(S.ITEMS.indexOf('fullDate') + 1) >= 0 &&
  capRows.indexOf(S.ITEMS.indexOf('date') + 1) < 0, JSON.stringify(capSet.errors) + ' ' + JSON.stringify(capRows));
delete Pebble.getActiveWatchInfo;
listeners.ready();
sent = []; ask({ type: 'set', settings: nine, preset: rInfo.active });
var eDict = sent.filter(function (d) { return d.LAYOUT; })[0] || {};
check('back on a Time 2 the same face sends 8 rows', eDict.LAYOUT === tt.BASE.layout, eDict.LAYOUT);
ask({ type: 'set', settings: copy(tt.BASE), preset: rInfo.active });

// Unknown and malformed messages answer with an error instead of throwing.
// The places weather: the "on the watch" line (the store runner waits for it) only after a full,
// good reply; a failed or short one says so instead.
(function () {
  var logs = [], log0 = console.log, send0 = Pebble.sendAppMessage;
  console.log = function (m) { logs.push(String(m)); };
  Pebble.sendAppMessage = function (d, ok) { sent.push(d); if (ok) ok(); };   // the watch acknowledges
  function placesReq(face) {
    var b = xhrs.length;
    ask({ type: 'set', settings: face, preset: ask({ type: 'get' }).active });
    return xhrs.slice(b).filter(function (x) { return /open-meteo/.test(x.url) && /&current=/.test(x.url); })[0];
  }
  function reading() { return { current: { temperature_2m: 20, is_day: 1, weather_code: 0 }, utc_offset_seconds: 0, timezone: 'UTC' }; }
  var face = copy(tt.BASE);
  try {
    var r = placesReq(face), n = r ? /latitude=([^&]*)/.exec(r.url)[1].split(',').length : 0;
    logs = []; r.status = 429; r.answer({ error: true });
    var failed = logs.join('\n');
    r = placesReq(face); logs = []; r.status = 200;
    r.answer(n > 1 ? [reading()] : {});
    var short = logs.join('\n');
    r = placesReq(face); logs = [];
    var all = []; for (var i = 0; i < n; i++) all.push(reading());
    r.answer(n > 1 ? all : all[0]);
    var good = logs.join('\n');
  } finally { console.log = log0; Pebble.sendAppMessage = send0; }
  check('places weather: the base face asks for some places', n > 0, String(n));
  check('places weather: HTTP 429 is a failed request, not "on the watch"', /request failed \(HTTP 429\)/.test(failed) && !/on the watch/.test(failed), failed);
  check('places weather: a reply short of a place is an error, not "on the watch"', /parse error/.test(short) && !/on the watch/.test(short), short);
  check('places weather: a full reply ends "on the watch"', /places weather on the watch/.test(good) && !/failed|error/.test(good), good);
})();
// The Pebble 2 Duo: 6 rows (empty, time, place weather, text, notification rows go first, slot
// rows last), black and white (the Light switch), no heart rate; the saved face is unchanged.
(function () {
  var duo = S.model('flint'), base = S.normalize(S.withDefaults(copy(tt.BASE)));
  var f = S.forModel(base, duo);
  check('Duo: the default face keeps day, clock, weather, meeting, bottom row', f.layout === 'HTTLKH', f.layout);
  check('Duo: its slot rows are the first and last', JSON.stringify(f.slotRows.map(function (r) { return r[0]; })) === JSON.stringify([base.slotRows[0][0], f.slotRows[1][0]]) && f.timeRows.length === 0, JSON.stringify(f.slotRows));
  check('Duo: no heart rate item', [].concat.apply([], f.slotRows).every(function (x) { return S.HR_ITEMS.indexOf(x) < 0; }));
  check('Duo: white on black by default', f.colors.bg === 'black' && f.colors.mode === 'none' && COL.validate(f.colors).length === 0, JSON.stringify(f.colors));
  var lit = copy(base); lit.light = true;
  check('Duo: Light is black on white', S.forModel(lit, duo).colors.bg === 'white');
  check('Time 2 and Round 2 keep their colours with Light on', JSON.stringify(S.forModel(lit, S.model('emery')).colors) === JSON.stringify(base.colors) &&
    JSON.stringify(S.forModel(lit, S.model('gabbro')).colors) === JSON.stringify(base.colors));
  check('Duo: the saved face is not changed', JSON.stringify(base) === JSON.stringify(S.normalize(S.withDefaults(copy(tt.BASE)))));
  var nine = copy(base); nine.layout = 'HTTLZZKHH'; nine.slotRows.push(['battery']);
  check('Duo: a 9-row face comes down to 6 too', S.forModel(nine, duo).layout.length === 6, S.forModel(nine, duo).layout);
  // rows the Duo hides stay in the face: its marks choose them (the meeting kept, a time row hidden)
  var marked = copy(base); marked.smallHide = '00001010';   // HTTLZZKH: hide the first time row and the meeting
  var fm = S.forModel(marked, duo);
  check('Duo: the face\'s marks choose the hidden rows', fm.layout === 'HTTLZH' && fm.timeRows.length === 1 && fm.timeRows[0].code === base.timeRows[1].code, fm.layout + ' ' + JSON.stringify(fm.timeRows.map(function (r) { return r.code; })));
  check('Duo: the marks never reach the watch', fm.smallHide === undefined);
  check('Time 2 shows every row of a marked face', S.forModel(marked, S.model('emery')).layout === 'HTTLZZKH');
  check('marks are kept when saved', S.normalize(S.withDefaults(copy(marked))).smallHide === '00001010');
  var wrong = copy(base); wrong.smallHide = '01000000';   // the large clock cannot hide
  check('marks out of step are dropped (worked out again)', S.normalize(S.withDefaults(wrong)).smallHide === undefined && S.forModel(wrong, duo).layout === 'HTTLKH');
  var few = copy(base); few.smallHide = '00000001';      // one mark where two rows must go
  check('too few marks (a row added on another watch): kept, and one more hidden', S.forModel(few, duo).layout === 'HTTLZK', S.forModel(few, duo).layout);
  var many = copy(base); many.smallHide = '00001110';   // three marks where two rows go (a row removed elsewhere)
  check('too many marks: the one chosen last shows again (the meeting)', S.forModel(many, duo).layout === 'HTTLKH', S.forModel(many, duo).layout);
  var bad = copy(base); bad.light = 'yes';
  check('light must be on or off', S.validate(bad, tt.TZ_KNOWN, tt.BADGE_ICONS).some(function (e) { return /light/.test(e); }));
  check('a face without light reads as off', S.withDefaults((function () { var x = copy(base); delete x.light; return x; })()).light === false);
})();
check('unknown type', ask({ type: 'nope' }).ok === false);
check('no message', ask(null).ok === false);

console.log(fails ? fails + ' failing' : 'all passed');
process.exit(fails ? 1 : 0);
