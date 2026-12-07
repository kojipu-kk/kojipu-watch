#!/usr/bin/env node
// The golden screenshot runner's own guards (tools/golden.py), without an emulator: test/golden_self.py.
//
// Run: node test/golden.test.js
var cp = require('child_process'), path = require('path');
// The runner needs Pillow; a machine without it (the release CI) has no runner to test.
if (cp.spawnSync('python3', ['-c', 'import PIL'], { encoding: 'utf8' }).status !== 0) {
  console.log('SKIP golden runner self-tests: python3 has no Pillow (pip install pillow)');
  process.exit(0);
}
var r = cp.spawnSync('python3', [path.join(__dirname, 'golden_self.py')], { encoding: 'utf8' });
process.stdout.write(r.stdout || ''); process.stderr.write(r.stderr || '');
process.exit(r.status === 0 ? 0 : 1);
