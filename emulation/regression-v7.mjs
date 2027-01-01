// SPDX-License-Identifier: GPL-2.0-only
// Run all eight supported V7 suites in independent model instances.
import {spawnSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {V7_SUITES} from './command-plans.mjs';

const args = process.argv.slice(2);
if (args.length !== 2) throw Error('usage: npm run boot:v7 -- firmware.{bin,uf2} vmlinux');
const runner = fileURLToPath(new URL('run-rp2040.mjs',import.meta.url));
const summaries = [];
let identity = null, ok = true;
for (const suite of V7_SUITES) {
  const run = spawnSync(process.execPath,[runner,'--suite',suite,...args],{encoding:'utf8',maxBuffer:4*1024*1024});
  process.stdout.write(run.stdout||''); process.stderr.write(run.stderr||'');
  const line = (run.stdout||'').split('\n').find(text => text.startsWith('RESULT '));
  if (!line || run.error || run.status !== 0) ok = false;
  if (!line) continue;
  const r = JSON.parse(line.slice(7));
  const hashes = [r.rawSha256,r.elfSha256,r.payloadSha256].join(':');
  if (identity && identity !== hashes) ok = false;
  identity = hashes;
  if (!r.pass || r.suite !== suite || r.tests.length !== r.expectedTests || !r.tests.every(t=>t.ok)) ok = false;
  summaries.push({suite,passed:r.tests.filter(t=>t.ok).length,expected:r.expectedTests});
}
const passed = summaries.reduce((n,r)=>n+r.passed,0), expected = summaries.reduce((n,r)=>n+r.expected,0);
ok &&= summaries.length===V7_SUITES.length && passed===82 && expected===82;
console.log('REGRESSION '+JSON.stringify({pass:ok,passed,expected,suites:summaries}));
process.exitCode = ok?0:1;
