#!/usr/bin/env node
// Checks every time zone in pkjs TZ_RULES against the system time-zone database
// (Node's ICU): hourly over the years below, and minute by minute around every
// real transition. The watch runtime has no ICU, so this is where the rules are proven.
//
// Run: node test/tz.test.js

var tt = require('../src/pkjs/index.js');

var FROM = Date.UTC(2025, 0, 1), TO = Date.UTC(2036, 0, 1);
var HOUR = 3600000, MINUTE = 60000;

function icuOffset(fmt, t) {
  var name = fmt.formatToParts(new Date(t)).filter(function (p) { return p.type === 'timeZoneName'; })[0].value;
  if (name === 'GMT') return 0;
  var m = /^GMT([+-])(\d{2}):(\d{2})$/.exec(name);
  var s = (Number(m[2]) * 3600 + Number(m[3]) * 60);
  return m[1] === '-' ? -s : s;
}

var zones = Object.keys(tt.TZ_RULES).concat(Object.keys(tt.TZ_ALIAS)), failures = 0, transitions = 0;   // aliases: the same rules as their table zone

// Every place in the public defaults and any preset names a zone in the table, so its
// offset is right before the first weather reply (a zone outside it comes from that reply).
[tt.DEFAULTS, tt.CONFIG].forEach(function (cfg) {
  cfg.timeRows.concat([cfg.main.home, cfg.main.fixed]).forEach(function (p) {
    if (p && !tt.TZ_KNOWN[p.tz]) { failures++; console.log('FAIL place ' + p.code + ': no rule for ' + p.tz); }
  });
});
zones.forEach(function (zone) {
  var fmt = new Intl.DateTimeFormat('en-US', { timeZone: zone, timeZoneName: 'longOffset' });
  var bad = [];
  function check(t) {
    var want = icuOffset(fmt, t), got = tt.tzOffset(zone, new Date(t));
    if (want !== got && bad.length < 5) bad.push(new Date(t).toISOString() + ' want ' + want + ' got ' + got);
    return want;
  }
  var prev = check(FROM);
  for (var t = FROM + HOUR; t < TO; t += HOUR) {
    var cur = check(t);
    if (cur !== prev) {                       // a transition in (t - 1h, t]: check each minute around it
      transitions++;
      for (var u = t - 2 * HOUR; u <= t + HOUR; u += MINUTE) check(u);
    }
    prev = cur;
  }
  if (bad.length) { failures++; console.log('FAIL ' + zone + '\n  ' + bad.join('\n  ')); }
  else console.log('OK   ' + zone);
});

console.log(zones.length + ' zones, ' + transitions + ' transitions, ' + failures + ' failing' +
  ' (ICU tz data ' + process.versions.tz + ')');
process.exit(failures ? 1 : 0);
