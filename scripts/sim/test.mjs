#!/usr/bin/env node
// test.mjs - run every tests/*.test script against build/yos.uf2.
//   node scripts/sim/test.mjs            (all tests)
//   node scripts/sim/test.mjs shell      (only tests whose name contains "shell")
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';

const root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..');
const image = path.join(root, 'build', 'yos.uf2');
const filter = process.argv[2] ?? '';
const tests = fs.readdirSync(path.join(root, 'tests'))
  .filter((f) => f.endsWith('.test') && f.includes(filter))
  .sort();

let failed = 0;
for (const t of tests) {
  const r = spawnSync(process.execPath,
    [path.join(root, 'scripts', 'sim', 'run.mjs'), image, '--script', path.join(root, 'tests', t), '--quiet'],
    // Hard limit: a test that hangs is killed and reported, never waited on forever.
    { encoding: 'utf8', timeout: 120000 });
  const ok = r.status === 0;
  if (r.error && r.error.code === 'ETIMEDOUT') r.stderr += '\n(killed: no result after 120 s)';
  if (!ok) failed++;
  console.log(`${ok ? 'PASS' : 'FAIL'}  ${t}`);
  if (!ok) console.log(r.stdout + r.stderr);
}
console.log(`\n${tests.length - failed}/${tests.length} tests passed`);
process.exit(failed ? 1 : 0);
