// Name a game's instruments from its MT-32 bank (patch 1, decoded). A program number picks an MT-32
// patch, and the patch a timbre: one of the bank's own, which carries its name, or a built-in preset,
// named from Roland's list in lib/sci.mjs.
// The AdLib and MT-32 arrangements of a sound use the same program numbers, so the name labels the
// AdLib bank's instrument of that number too.
// Usage: node names.mjs <decoded patch-001 .bin> [program numbers, comma separated]
import fs from 'node:fs';
import { readMt32Bank } from '../../lib/sci.mjs';

const [file, list] = process.argv.slice(2);
if (!file) {
  console.error('usage: node names.mjs <decoded patch-001 .bin> [program numbers, comma separated]');
  process.exit(2);
}
let bank;
try {
  bank = readMt32Bank(fs.readFileSync(file));
} catch (err) {
  console.error(`names.mjs: ${err.message}`);
  process.exit(1);
}
console.log(`display messages: ${bank.messages.map((m) => JSON.stringify(m)).join(' ')}`);
console.log(`${bank.timbres.length} timbres of its own, ${bank.patches.length} programs`);
const wanted = list ? list.split(',').map(Number) : bank.patches.map((p) => p.program);
for (const n of wanted) {
  const p = bank.patches[n];
  let what = 'not in the bank';
  if (p && p.own) what = `"${p.name ?? '?'}" (the bank's own timbre ${p.timbre})`;
  else if (p) what = `"${p.name ?? '?'}" (MT-32 ${p.group} timbre ${p.timbre})`;
  console.log(`program ${String(n).padStart(2)}: ${what}`);
}
