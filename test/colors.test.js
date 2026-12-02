#!/usr/bin/env node
// Colour themes: every offered combination is readable, and the watch gets well-formed bytes.
//
// Run: node test/colors.test.js

var C = require('../src/pkjs/colors.js');

var fails = 0;
function check(name, cond, detail) {
  if (!cond) { fails++; console.log('FAIL ' + name + (detail ? '\n  ' + detail : '')); }
  else console.log('OK   ' + name);
}

Object.keys(C.BACKGROUNDS).forEach(function (bg) {
  var hex = C.BACKGROUNDS[bg][0], text = C.textFor(bg);
  check(bg + ': text 7:1', C.contrast(text, hex) >= 7, text + ' ' + C.contrast(text, hex).toFixed(2));
  var acc = C.accentsFor(bg);
  check(bg + ': at least 6 accents', acc.length >= 6, acc.join(','));
  check(bg + ': every accent 3:1 (or an exception)', acc.every(function (a) { return C.contrast(C.ACCENTS[a][0], hex) >= 3 || (C.EXCEPTIONS[bg] || []).indexOf(a) >= 0; }));
  check(bg + ': fits the watch (at most 40 accents)', acc.length <= 40, acc.length);
  check(bg + ': default accent offered', acc.indexOf(C.defaultAccent(bg)) >= 0);
  [['daytime', C.daytimeFor(bg), 4], ['temperature', C.temperatureFor(bg), 6]].forEach(function (x) {
    check(bg + ': ' + x[0] + ' steps readable', x[1].length === x[2] && x[1].every(function (a) { return acc.indexOf(a) >= 0; }), x[1].join(','));
  });
  [['daytime', C.daytimeFor(bg)], ['temperature', C.temperatureFor(bg)]].forEach(function (x) {
    check(bg + ': each ' + x[0] + ' step differs from the one before', x[1].every(function (a, i) { return i === 0 || a !== x[1][i - 1]; }), x[1].join(','));
  });
  var b = C.watchBytes({ bg: bg, accent: C.defaultAccent(bg), mode: 'hourly' });
  check(bg + ': watch bytes', b[0] === 1 && b.length === 6 + b[5] + 10 && b[5] === C.autoAccentsFor(bg).length && b[4] === 1 &&
    b.every(function (v, i) { return i === 0 || i === 4 || i === 5 || (v & 0xC0) === 0xC0; }), JSON.stringify(b));
});

check('red on black is 0xF0', C.argb('#FF0000') === 0xF0);
check('the default theme is valid', C.validate({ bg: 'black', accent: 'red', mode: 'fixed' }).length === 0);
check('unreadable accent refused', C.validate({ bg: 'white', accent: 'yellow', mode: 'fixed' }).length === 1);
check('unknown background refused', C.validate({ bg: 'pink', accent: 'red', mode: 'fixed' }).length === 1);
check('unknown mode refused', C.validate({ bg: 'black', accent: 'red', mode: 'disco' }).length === 1);
check('inherited name refused', C.validate({ bg: 'constructor', accent: 'red', mode: 'fixed' }).length === 1);
check('array refused', C.validate([]).length === 1);

check('no accent is a mode', C.validate({ bg: 'royal', accent: 'yellow', mode: 'none' }).length === 0 &&
  C.watchBytes({ bg: 'royal', accent: 'yellow', mode: 'none' })[4] === 4);
check('all text in the accent sets the mode flag', C.watchBytes({ bg: 'black', accent: 'red', mode: 'hourly', allAccent: true })[4] === (1 | 0x80) &&
  C.watchBytes({ bg: 'black', accent: 'red', mode: 'none', allAccent: true })[4] === 4);
check('allAccent must be on or off', C.validate({ bg: 'black', accent: 'red', mode: 'fixed', allAccent: 'yes' }).length === 1);
check('saved forest becomes dark green', C.migrate({ bg: 'forest', accent: 'lime', mode: 'fixed' }).bg === 'darkgreen');
check('retired backgrounds are gone', ['forest', 'teal', 'graphite', 'mint', 'navy'].every(function (b) { return !C.BACKGROUNDS[b]; }));
var m1 = C.migrate({ bg: 'graphite', accent: 'yellow', mode: 'hourly' });
check('retired background moves to its stand-in, accent kept when it reads', m1.bg === 'black' && m1.accent === 'yellow' && m1.mode === 'hourly', JSON.stringify(m1));
var m2 = C.migrate({ bg: 'mint', accent: 'green', mode: 'fixed' });
check('an accent that no longer reads becomes the default', m2.bg === 'sky' && m2.accent === C.defaultAccent('sky') && C.validate(m2).length === 0, JSON.stringify(m2));
var m3 = C.migrate({ bg: 'royal', accent: 'ocean', mode: 'fixed' });
check('ocean on royal blue (under 3:1) is replaced', m3.accent !== 'ocean' && C.validate(m3).length === 0, JSON.stringify(m3));
var m4 = C.migrate({ bg: 'navy', accent: 'yellow', mode: 'hourly' });
check('navy (retired) becomes royal blue, its accent kept when it reads', m4.bg === 'royal' && m4.accent === 'yellow' && !C.BACKGROUNDS.navy, JSON.stringify(m4));
check('64 watch colours', C.WATCH_COLORS.length === 64 && C.WATCH_COLORS.indexOf('#55AAFF') >= 0);
var cu = { bg: 'custom', accent: 'red', mode: 'fixed', custom: { bg: '#005555', text: '#FFFFAA', accent: '#FF5500' } };
check('custom colours valid', C.validate(cu).length === 0);
check('custom needs watch colours', C.validate({ bg: 'custom', accent: 'red', mode: 'fixed', custom: { bg: '#123456', text: '#FFFFFF', accent: '#FF0000' } }).length === 1);
check('custom has one accent', C.validate({ bg: 'custom', accent: 'red', mode: 'hourly', custom: cu.custom }).length === 1);
var cb = C.watchBytes(cu);
check('custom watch bytes', cb.length === 6 + 1 + 10 && cb[1] === C.argb('#005555') && cb[2] === C.argb('#FFFFAA') && cb[3] === C.argb('#FF5500') &&
  cb[4] === 0x40 && cb.slice(6).every(function (v) { return v === C.argb('#FF5500'); }), JSON.stringify(cb));
check('custom text on its own background refused', C.validate({ bg: 'custom', accent: 'red', mode: 'fixed', custom: { bg: '#005555', text: '#005555', accent: '#FF0000' } }).length === 1);
check('custom kept by migrate', C.migrate(cu).custom === cu.custom);
check('red reads on white, plum and cream now', ['white', 'plum', 'cream', 'royal', 'wine', 'sky'].every(function (b) { return C.accentsFor(b).indexOf('red') >= 0; }));
check('the first 20 accent ids keep their place (saved hourly lists)', Object.keys(C.ACCENTS).slice(0, 20).join() === 'red,orange,amber,yellow,lime,green,aqua,cyan,azure,blue,violet,magenta,pink,crimson,rust,jade,ocean,moss,purple,berry');
check('red on dark green is not offered (the exception was taken back)', C.accentsFor('darkgreen').indexOf('red') < 0 && C.migrate({ bg: 'darkgreen', accent: 'red', mode: 'fixed' }).accent !== 'red');
var sk = { bg: 'black', accent: 'red', mode: 'hourly', skip: ['red', 'orange'] };
check('left-out colours: valid, not in the hourly list', C.validate(sk).length === 0 &&
  C.watchBytes(sk)[5] === C.autoAccentsFor('black').length - 2 && C.rotation(sk).indexOf('red') < 0);
check('at least 2 colours stay in the rotation', C.validate({ bg: 'black', accent: 'red', mode: 'hourly', skip: C.autoAccentsFor('black').slice(1) }).length === 1);
check('left out: accent names only', C.validate({ bg: 'black', accent: 'red', mode: 'hourly', skip: ['nope'] }).length === 1);
check('left-out colours only matter for the hourly change', C.validate({ bg: 'black', accent: 'red', mode: 'fixed', skip: C.autoAccentsFor('black') }).length === 0);
console.log(fails ? fails + ' failing' : 'all passed');
process.exit(fails ? 1 : 0);
