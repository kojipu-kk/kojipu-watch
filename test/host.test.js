#!/usr/bin/env node
// Host C tests: compiles every test/host/*_test.c with the computer's C compiler, together with the
// watch sources it lists ("// sources: a.c b.c", under src/c), and runs it. Only SDK-free watch code
// can be tested this way (no pebble.h): the fitting solver and its tables are written for it.
//
// Run: node test/host.test.js
var fs = require('fs'), path = require('path'), cp = require('child_process'), os = require('os');

var ROOT = path.join(__dirname, '..'), DIR = path.join(__dirname, 'host');
var CC = process.env.CC || 'cc';
var out = fs.mkdtempSync(path.join(os.tmpdir(), 'kw-host-'));
var failed = 0, files = fs.readdirSync(DIR).filter(function (f) { return /_test\.c$/.test(f); }).sort();
files.forEach(function (f) {
  var src = fs.readFileSync(path.join(DIR, f), 'utf8');
  var m = /^\/\/ sources:(.*)$/m.exec(src);
  var extra = m ? m[1].trim().split(/\s+/).filter(Boolean).map(function (s) { return path.join(ROOT, 'src', 'c', s); }) : [];
  var bin = path.join(out, f.replace(/\.c$/, ''));
  var args = ['-std=c99', '-Wall', '-Wextra', '-Werror', '-O1', '-I', path.join(ROOT, 'src', 'c'), '-I', DIR,
              '-o', bin, path.join(DIR, f)].concat(extra);
  var c = cp.spawnSync(CC, args, { encoding: 'utf8' });
  if (c.status !== 0) { failed++; console.log('FAIL compile ' + f + '\n' + c.stderr); return; }
  var r = cp.spawnSync(bin, [], { encoding: 'utf8' });
  process.stdout.write(f + ': ' + r.stdout);
  if (r.status !== 0) failed++;
});
fs.rmSync(out, { recursive: true, force: true });
console.log(failed ? 'FAIL ' + failed + ' of ' + files.length + ' host test files' : 'OK ' + files.length + ' host test files');
process.exit(failed ? 1 : 0);
