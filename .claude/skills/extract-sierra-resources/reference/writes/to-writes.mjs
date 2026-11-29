// Turn an SCI1 sound's AdLib track into a write list for RBPLAYER (.RBW): the register writes the
// game's own AdLib driver would make, timed in 1,024ths of a second, on the nine OPL3 channels ReBeep
// never uses. Reads the game's zip in memory: the sound, the AdLib bank (patch 3) and ADL.DRV's tables.
// Usage: node to-writes.mjs <game zip> <sound number> <out .RBW> [--folder <zip folder>] [--dump <n>]
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { readAdlibPatch } from '../../lib/sci.mjs';
import { openSci1, SCI1 } from '../../lib/sci1.mjs';
import { adlibWrites, readAdlDriver } from '../../lib/adl.mjs';
import { decodeWrites, encodeWrites, RBW } from '../../lib/writes.mjs';

const usage = 'usage: node to-writes.mjs <game zip> <sound number> <out .RBW> [--folder <zip folder>] [--dump <n>]';
const args = process.argv.slice(2);
const opt = (name) => {
  const i = args.indexOf(name);
  if (i < 0) return undefined;
  const [, v] = args.splice(i, 2);
  return v;
};
const folder = opt('--folder');
const dump = Number(opt('--dump') ?? 0);
const [zipFile, num, outFile] = args;
if (!zipFile || !/^\d+$/.test(num ?? '') || !outFile) {
  console.error(usage);
  process.exit(2);
}
// Game content stays out of any repository, this one included.
const repo = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..', '..', '..', '..', '..');
const rel = path.relative(repo, path.resolve(outFile));
if (!rel.startsWith('..') && !path.isAbsolute(rel)) {
  console.error(`to-writes.mjs: ${outFile} is inside the repository; write it to a scratch folder`);
  process.exit(2);
}

const mmss = (s) => `${Math.floor(s / 60)}:${String(Math.round(s % 60)).padStart(2, '0')}`;
try {
  const g = openSci1(zipFile, folder);
  const sound = g.find(SCI1.sound, Number(num));
  const bank = readAdlibPatch(g.find(SCI1.patch, 3));
  const drv = readAdlDriver(g.file('ADL.DRV'));
  const r = adlibWrites(sound, bank, drv);
  const buf = encodeWrites(r.writes, { end: r.end });
  fs.mkdirSync(path.dirname(path.resolve(outFile)), { recursive: true });
  fs.writeFileSync(outFile, buf);

  const n = r.notes;
  const back = decodeWrites(buf);
  console.log(`sound ${num}: ${n.written} notes written; ${n.full} play to their end, ${n.cut} are cut short, ${n.dropped} never sound, ${n.range} out of range`);
  for (const [ch, s] of Object.entries(r.channels)) {
    console.log(`  channel ${ch.padStart(2)}: ${s.written} written, ${s.full} full, ${s.cut} cut, ${s.dropped} silent${s.range ? `, ${s.range} out of range` : ''}`);
  }
  console.log(`${back.writes.length} writes, ${mmss(back.length / RBW.rate)} long, ${buf.length} bytes: ${outFile}`);
  for (const w of back.writes.slice(0, dump)) {
    const reg = `${w.reg & 0x100 ? '1' : '0'}:${(w.reg & 0xff).toString(16).toUpperCase().padStart(2, '0')}h`;
    console.log(`  ${(w.time / RBW.rate).toFixed(3).padStart(8)} s  ${reg} = ${w.val.toString(16).toUpperCase().padStart(2, '0')}h`);
  }
} catch (err) {
  console.error(`to-writes.mjs: ${err.message}`);
  process.exit(1);
}
