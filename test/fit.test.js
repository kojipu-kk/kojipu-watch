#!/usr/bin/env node
// The settings page's copy of the row fitting (src/config.html, between FIT-BEGIN and FIT-END)
// decides exactly as the watch's src/c/fit.c, on random rows.
//
// Run: node test/fit.test.js
var fs = require('fs'), path = require('path'), cp = require('child_process'), os = require('os');
var root = path.join(__dirname, '..');
var html = fs.readFileSync(path.join(root, 'src', 'config.html'), 'utf8');
var m = /\/\/ FIT-BEGIN\n([\s\S]*?)\/\/ FIT-END/.exec(html);
if (!m) { console.log('FAIL no FIT-BEGIN ... FIT-END block in src/config.html'); process.exit(1); }
var fitRow = new Function(m[1] + '\nreturn fitRow;')();

var dir = fs.mkdtempSync(path.join(os.tmpdir(), 'kw-fit-'));
var bin = path.join(dir, 'fit_cli');
cp.execFileSync('cc', ['-std=c99', '-Wall', '-Werror', '-I', path.join(root, 'src', 'c'), '-o', bin,
  path.join(__dirname, 'host', 'tools', 'fit_cli.c'), path.join(root, 'src', 'c', 'fit.c')]);

var seed = 12345;
function rnd(n) { seed = (seed * 1103515245 + 12345) & 0x7fffffff; return seed % n; }
var cases = [], input = [];
for (var c = 0; c < 20000; c++) {
  var room = 60 + rnd(200), items = [];
  var line = [room];
  for (var j = 0; j < 3; j++) {
    var n = rnd(5) ? 1 + rnd(3) : 0, w = [], cur = 10 + rnd(200);
    for (var f = 0; f < n; f++) { w.push(cur); cur = Math.max(1, cur - 1 - rnd(60)); }
    items.push(n ? { w: w } : null);
    line.push(n);
    for (var k = 0; k < 4; k++) line.push(w[k] || 0);
  }
  cases.push({ room: room, items: items });
  input.push(line.join(' '));
}
var out = cp.execFileSync(bin, { input: input.join('\n') + '\n' }).toString().trim().split('\n');
var bad = 0;
cases.forEach(function (t, i) {
  var js = fitRow(t.items, t.room, 4).join(' ');
  if (js !== out[i]) { if (bad++ < 5) console.log('  differ: room ' + t.room + ' ' + JSON.stringify(t.items) + ': page ' + js + ', watch ' + out[i]); }
});
fs.rmSync(dir, { recursive: true, force: true });
if (bad) { console.log('FAIL ' + bad + ' of ' + cases.length + ' rows fit differently on the page'); process.exit(1); }
console.log('OK ' + cases.length + ' rows fit the same on the page and the watch');
