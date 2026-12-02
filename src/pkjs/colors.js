// Colour themes: curated backgrounds and accents from the watch's 64 colours, and the rules
// that keep every pair readable. No colour codes are typed by the user; only these ids.
//
// Readability (WCAG contrast ratio): text on the background at least 7:1, an accent on the
// background at least 3:1 (WCAG's level for large text, which all of the face is). Checked here
// for every choice and by test/colors.test.js.
// The watch has four levels per channel (00, 55, AA, FF), so nothing is darker than the 55
// shades: the dark backgrounds are the ones of those that keep many accents readable.

// id -> [hex, English, Japanese]
var BACKGROUNDS = {
  black:    ['#000000', 'Black', 'ブラック'],
  white:    ['#FFFFFF', 'White', 'ホワイト'],
  royal:    ['#0000AA', 'Royal blue', 'ロイヤルブルー'],
  wine:     ['#550000', 'Wine', 'ワイン'],
  plum:     ['#550055', 'Plum', 'プラム'],
  darkgreen: ['#005500', 'Dark green', 'ダークグリーン'],   // the darkest green; 6 accents read on it (no red)
  cream:    ['#FFFFAA', 'Cream', 'クリーム'],
  sky:      ['#AAFFFF', 'Sky', 'スカイ']
};
// Backgrounds offered before (too few readable accents): saved settings move to these.
var RETIRED = { forest: 'darkgreen', teal: 'royal', navy: 'royal', graphite: 'black', mint: 'sky' };   // navy: one blue is enough   // forest came back as darkgreen
var ACCENTS = {
  red:     ['#FF0000', 'Red', 'レッド'],
  orange:  ['#FF5500', 'Orange', 'オレンジ'],
  amber:   ['#FFAA00', 'Amber', 'アンバー'],
  yellow:  ['#FFFF00', 'Yellow', 'イエロー'],
  lime:    ['#AAFF00', 'Lime', 'ライム'],
  green:   ['#00FF00', 'Green', 'グリーン'],
  aqua:    ['#55FFAA', 'Aqua', 'アクア'],
  cyan:    ['#00FFFF', 'Cyan', 'シアン'],
  azure:   ['#55AAFF', 'Azure', 'アジュール'],
  blue:    ['#0055FF', 'Blue', 'ブルー'],
  violet:  ['#AA55FF', 'Violet', 'バイオレット'],
  magenta: ['#FF00FF', 'Magenta', 'マゼンタ'],
  pink:    ['#FF55AA', 'Pink', 'ピンク'],
  crimson: ['#AA0000', 'Crimson', 'クリムゾン'],
  rust:    ['#AA5500', 'Rust', 'ラスト'],
  jade:    ['#00AA55', 'Jade', 'ジェイド'],
  ocean:   ['#0000AA', 'Ocean', 'オーシャン'],
  moss:    ['#005500', 'Moss', 'モス'],
  purple:  ['#5500AA', 'Purple', 'パープル'],
  berry:   ['#AA0055', 'Berry', 'ベリー'],
  coral:   ['#FF5555', 'Coral', 'コーラル'],
  peach:   ['#FFAA55', 'Peach', 'ピーチ'],
  lemon:   ['#FFFF55', 'Lemon', 'レモン'],
  leaf:    ['#55FF55', 'Leaf', 'リーフ'],
  ice:     ['#55FFFF', 'Ice', 'アイス'],
  cerulean: ['#00AAFF', 'Cerulean', 'セルリアン'],
  teal:    ['#00AAAA', 'Teal', 'ティール'],
  indigo:  ['#5555FF', 'Indigo', 'インディゴ'],
  lavender: ['#AAAAFF', 'Lavender', 'ラベンダー'],
  orchid:  ['#FF55FF', 'Orchid', 'オーキッド'],
  rose:    ['#FF0055', 'Rose', 'ローズ'],
  olive:   ['#AAAA00', 'Olive', 'オリーブ'],
  grape:   ['#AA00AA', 'Grape', 'グレープ'],
  silver:  ['#AAAAAA', 'Silver', 'シルバー'],
  gray:    ['#555555', 'Grey', 'グレー']
};
var MODES = ['fixed', 'hourly', 'daytime', 'temperature', 'none'];
// Custom: bg 'custom' with { custom: { bg, text, accent } }, each one of the watch's 64 colours
// (every channel 00, 55, AA or FF); one fixed accent. Readability is the user's choice there.
var CUSTOM = 'custom';
var LEVELS = ['00', '55', 'AA', 'FF'];
var WATCH_COLORS = [];
LEVELS.forEach(function (r) { LEVELS.forEach(function (g) { LEVELS.forEach(function (b) { WATCH_COLORS.push('#' + r + g + b); }); }); });
function watchColor(v) { return typeof v === 'string' && WATCH_COLORS.indexOf(v.toUpperCase()) >= 0; }   // none: no accent, all in the text colour
// Pairs offered although under the rule (a design choice), accepted by the watch too (main.c readable_pair).
var EXCEPTIONS = {};   // (red on dark green was one, taken back: it did not look right)
var MIN_ACCENT = 3;   // WCAG's level for large text: everything on the face is large bold pixel text

// Changing accents: preferred hues in order, the first readable one on the background wins.
// Each step differs from the one before it.
var DAYTIME = [            // dawn 5-9, day 9-17, evening 17-21, night 21-5
  ['amber', 'orange', 'rust'],
  ['yellow', 'cyan', 'jade', 'ocean', 'moss'],
  ['red', 'crimson', 'berry', 'pink', 'magenta', 'orange'],
  ['violet', 'blue', 'purple', 'azure', 'ocean']
];
var TEMPERATURE = [        // below 0, 0-10, 10-18, 18-25, 25-32, 32 °C and up
  ['blue', 'ocean', 'violet', 'purple', 'azure'],
  ['cyan', 'azure', 'ocean', 'blue'],
  ['green', 'jade', 'lime', 'aqua', 'moss'],
  ['yellow', 'amber', 'rust', 'orange'],
  ['orange', 'rust', 'amber', 'pink', 'crimson'],
  ['red', 'crimson', 'berry', 'magenta', 'pink']
];

function channel(h) {
  var c = parseInt(h, 16) / 255;
  return c <= 0.03928 ? c / 12.92 : Math.pow((c + 0.055) / 1.055, 2.4);
}
function luminance(hex) {
  return 0.2126 * channel(hex.substr(1, 2)) + 0.7152 * channel(hex.substr(3, 2)) + 0.0722 * channel(hex.substr(5, 2));
}
function contrast(a, b) {
  var x = luminance(a), y = luminance(b);
  return (Math.max(x, y) + 0.05) / (Math.min(x, y) + 0.05);
}

// Text is white or black, whichever reads better on the background.
function textFor(bg) {
  var hex = BACKGROUNDS[bg][0];
  return contrast('#FFFFFF', hex) >= contrast('#000000', hex) ? '#FFFFFF' : '#000000';
}
// Accents readable on a background, in the order of ACCENTS, without the exceptions: the ones
// the automatic modes (hourly, time of day, temperature) turn through.
function autoAccentsFor(bg) {
  var hex = BACKGROUNDS[bg][0];
  return Object.keys(ACCENTS).filter(function (a) { return contrast(ACCENTS[a][0], hex) >= MIN_ACCENT; });
}
// Accents offered on a background (as "One colour"): the readable ones and the exceptions.
function accentsFor(bg) {
  var hex = BACKGROUNDS[bg][0];
  var extra = has(EXCEPTIONS, bg) ? EXCEPTIONS[bg] : [];
  return Object.keys(ACCENTS).filter(function (a) { return contrast(ACCENTS[a][0], hex) >= MIN_ACCENT || extra.indexOf(a) >= 0; });
}
function pick(prefs, allowed) {
  for (var i = 0; i < prefs.length; i++) if (allowed.indexOf(prefs[i]) >= 0) return prefs[i];
  return allowed[0];
}
// One accent per step: its first readable preference that differs from the step before.
// A step with no readable preference takes an unused readable accent, so it still changes.
function steps(groups, bg) {
  var a = autoAccentsFor(bg), out = [];   // never an exception: an automatic change must stay readable
  groups.forEach(function (prefs, i) {
    var prev = out[i - 1], ok = prefs.filter(function (x) { return a.indexOf(x) >= 0 && x !== prev; });
    // none of its hues reads here: a readable accent not used yet (else any but the one before)
    var unused = a.filter(function (x) { return x !== prev && out.indexOf(x) < 0; });
    var other = a.filter(function (x) { return x !== prev; });
    out.push(ok.length ? ok[0] : unused.length ? unused[0] : other.length ? other[0] : a[0]);
  });
  return out;
}
function daytimeFor(bg) { return steps(DAYTIME, bg); }
function temperatureFor(bg) { return steps(TEMPERATURE, bg); }
// The accent a background starts with: red where it reads, else the first that does.
function defaultAccent(bg) { return pick(['red', 'crimson'], accentsFor(bg)); }

function has(o, k) { return typeof k === 'string' && Object.prototype.hasOwnProperty.call(o, k); }

// A saved choice brought to the current palette: a retired background becomes its stand-in,
// an accent that no longer reads there becomes that background's default. Anything else
// is returned unchanged (validate() still judges it).
function migrate(c) {
  if (!c || typeof c !== 'object' || Object.prototype.toString.call(c) === '[object Array]') return c;
  var o = { bg: c.bg, accent: c.accent, mode: c.mode };
  if (c.allAccent !== undefined) o.allAccent = c.allAccent;
  if (c.custom !== undefined) o.custom = c.custom;
  if (c.skip !== undefined) o.skip = c.skip;
  if (c.skipBy && typeof c.skipBy === 'object' && Object.prototype.toString.call(c.skipBy) !== '[object Array]') {
    // left-out colours of the other backgrounds: a malformed entry is dropped, the rest kept
    var sb = {};
    Object.keys(c.skipBy).forEach(function (k) {
      var v = c.skipBy[k];
      if (has(BACKGROUNDS, k) && Object.prototype.toString.call(v) === '[object Array]') {
        var ok = v.filter(function (a) { return has(ACCENTS, a); });
        if (ok.length) sb[k] = ok;
      }
    });
    if (Object.keys(sb).length) o.skipBy = sb;
  }
  if (has(RETIRED, o.bg)) { o.bg = RETIRED[o.bg]; delete o.skip; }   // left-out colours belong to the old background
  if (has(BACKGROUNDS, o.bg) && has(ACCENTS, o.accent) && accentsFor(o.bg).indexOf(o.accent) < 0) o.accent = defaultAccent(o.bg);
  return o;
}

// Problems with a { bg, accent, mode, allAccent? } choice (empty when fine). allAccent draws
// all text in the accent too (not with 'none', which has no accent).
function validate(c) {
  if (!c || typeof c !== 'object' || Object.prototype.toString.call(c) === '[object Array]') return ['colors: missing'];
  var errors = [];
  if (c.bg === CUSTOM) {
    var u = c.custom;
    if (!u || typeof u !== 'object' || !watchColor(u.bg) || !watchColor(u.text) || !watchColor(u.accent)) errors.push('colors.custom: background, text and accent, each one of the watch colours');
    if (c.mode !== 'fixed') errors.push('colors.mode: one accent with custom colours');
    else if (u && (String(u.text).toUpperCase() === String(u.bg).toUpperCase() || String(u.accent).toUpperCase() === String(u.bg).toUpperCase()))
      errors.push('colors.custom: text and accent must differ from the background');
  } else if (!has(BACKGROUNDS, c.bg)) errors.push('colors.bg: unknown background ' + c.bg);
  else if (!has(ACCENTS, c.accent) || accentsFor(c.bg).indexOf(c.accent) < 0) errors.push('colors.accent: not readable on ' + c.bg);
  if (MODES.indexOf(c.mode) < 0) errors.push('colors.mode: one of ' + MODES.join(', '));
  if (c.allAccent !== undefined && typeof c.allAccent !== 'boolean') errors.push('colors.allAccent: on or off');
  // skip: accents left out of the hourly rotation (at least 2 stay in)
  if (c.skip !== undefined) {
    if (Object.prototype.toString.call(c.skip) !== '[object Array]' || !c.skip.every(function (a) { return has(ACCENTS, a); }))
      errors.push('colors.skip: accent names');
    else if (c.mode === 'hourly' && has(BACKGROUNDS, c.bg) && rotation(c).length < 2) errors.push('colors.skip: at least 2 colours stay in the rotation');
  }
  return errors;
}

// The watch's GColor8 byte: 0b11RRGGBB.
function argb(hex) {
  function two(h) { return parseInt(h, 16) >> 6; }
  return 0xC0 | (two(hex.substr(1, 2)) << 4) | (two(hex.substr(3, 2)) << 2) | two(hex.substr(5, 2));
}

// What the watch needs (COLORS bytes): version, background, text, accent, mode (+0x80: all
// text in the accent),
// the readable accents (count + list) for the hourly mode, 4 daytime and 6 temperature accents.
// The hourly rotation: the readable accents without the ones left out.
function rotation(c) {
  var skip = Object.prototype.toString.call(c.skip) === '[object Array]' ? c.skip : [];
  return autoAccentsFor(c.bg).filter(function (a) { return skip.indexOf(a) < 0; });
}
function watchBytes(c) {
  if (c.bg === CUSTOM) {   // one accent for every step (only the fixed mode is offered)
    var a = argb(c.custom.accent), cb = [1, argb(c.custom.bg), argb(c.custom.text), a, 0x40 | (c.allAccent ? 0x80 : 0), 1, a];   // 0x40: custom
    for (var k = 0; k < 10; k++) cb.push(a);
    return cb;
  }
  var rot = rotation(c), list = c.mode === 'hourly' && rot.length ? rot : autoAccentsFor(c.bg);   // the hourly list: readable ones, without the left-out ones
  // the accent byte (also what temperature shows before its first reading): an exception
  // only as the one fixed colour, else the background's first readable default
  var auto = autoAccentsFor(c.bg), acc = c.mode === 'fixed' || auto.indexOf(c.accent) >= 0 ? c.accent : pick(['red', 'crimson'], auto);
  var mode = MODES.indexOf(c.mode) | (c.allAccent && c.mode !== 'none' ? 0x80 : 0);
  var b = [1, argb(BACKGROUNDS[c.bg][0]), argb(textFor(c.bg)), argb(ACCENTS[acc][0]), mode, list.length];
  list.forEach(function (a) { b.push(argb(ACCENTS[a][0])); });
  daytimeFor(c.bg).forEach(function (a) { b.push(argb(ACCENTS[a][0])); });
  temperatureFor(c.bg).forEach(function (a) { b.push(argb(ACCENTS[a][0])); });
  return b;
}

// Everything the settings page needs to offer and preview the choices.
function pageInfo() {
  var bgs = {};
  Object.keys(BACKGROUNDS).forEach(function (bg) {
    bgs[bg] = { hex: BACKGROUNDS[bg][0], en: BACKGROUNDS[bg][1], ja: BACKGROUNDS[bg][2], text: textFor(bg),
                accents: accentsFor(bg), autoAccents: autoAccentsFor(bg), daytime: daytimeFor(bg), temperature: temperatureFor(bg) };
  });
  return { backgrounds: bgs, accents: ACCENTS, modes: MODES, order: Object.keys(BACKGROUNDS), retired: RETIRED, watchColors: WATCH_COLORS };
}

module.exports = {
  BACKGROUNDS: BACKGROUNDS, ACCENTS: ACCENTS, MODES: MODES, contrast: contrast, textFor: textFor,
  accentsFor: accentsFor, daytimeFor: daytimeFor, temperatureFor: temperatureFor, defaultAccent: defaultAccent,
  validate: validate, argb: argb, watchBytes: watchBytes, pageInfo: pageInfo, migrate: migrate, RETIRED: RETIRED, EXCEPTIONS: EXCEPTIONS, autoAccentsFor: autoAccentsFor, rotation: rotation,
  CUSTOM: CUSTOM, WATCH_COLORS: WATCH_COLORS
};
