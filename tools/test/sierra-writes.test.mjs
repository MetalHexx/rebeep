// The extraction skill's writes activity: the ADL.DRV copy (lib/adl.mjs), the .RBW layout
// (lib/writes.mjs) and to-writes.mjs, on a made-up SCI1 game built at test time (scifixture.mjs).
// No game files are involved.
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { test } from 'node:test';
import { fileURLToPath } from 'node:url';
import { adlibWrites, readAdlDriver } from '../../.claude/skills/extract-sierra-resources/lib/adl.mjs';
import { readAdlibPatch } from '../../.claude/skills/extract-sierra-resources/lib/sci.mjs';
import { decodeWrites, encodeWrites } from '../../.claude/skills/extract-sierra-resources/lib/writes.mjs';
import { makeTempDir, removeDir } from './helpers.mjs';
import { bank, channel, driver, gameZip, sound, tables, voiceTrack } from './scifixture.mjs';

const here = path.dirname(fileURLToPath(import.meta.url));
const repo = path.resolve(here, '..', '..');
const script = path.join(repo, '.claude', 'skills', 'extract-sierra-resources', 'reference', 'writes', 'to-writes.mjs');
const patches = () => readAdlibPatch(bank());

function run(args) {
  const r = spawnSync(process.execPath, [script, ...args], { encoding: 'utf8', timeout: 30000 });
  if (r.error) throw r.error;
  return { code: r.status, out: r.stdout, err: r.stderr };
}

// The nine channels' registers, with the bank in bit 8, and BDh.
function allowed() {
  const op = [0x00, 0x01, 0x02, 0x08, 0x09, 0x0a, 0x10, 0x11, 0x12];
  const ok = new Set([0xbd]);
  for (let v = 0; v < 9; v++) {
    const b = v < 6 ? 0 : 0x100;
    for (const r of [0xa0, 0xb0, 0xc0]) ok.add(b | (r + v));
    for (const r of [0x20, 0x40, 0x60, 0x80, 0xe0]) for (const o of [0, 3]) ok.add(b | (r + op[v] + o));
  }
  return ok;
}

test('adlibWrites: the voice rules give the counts an independent replay of them gives', () => {
  const r = adlibWrites(voiceTrack(), patches(), tables());
  // An independent replay of the same rules on this made-up track, checked by hand for channel 1.
  assert.deepEqual(r.notes, { written: 17, full: 5, cut: 8, dropped: 3, range: 1 });
  assert.deepEqual(r.channels, {
    1: { written: 7, full: 2, cut: 3, dropped: 1, range: 1 },
    2: { written: 7, full: 2, cut: 5, dropped: 0, range: 0 },
    3: { written: 2, full: 1, cut: 0, dropped: 1, range: 0 },
    4: { written: 1, full: 0, cut: 0, dropped: 1, range: 0 },
  });
  assert.equal(r.end, 80);
});

test('adlibWrites: writes only the nine channels and BDh, voices 6 to 8 in bank 1', () => {
  const { writes } = adlibWrites(voiceTrack(), patches(), tables());
  const ok = allowed();
  assert.deepEqual(writes.filter((w) => !ok.has(w.reg)), []);
  for (const reg of [0x01, 0x08, 0x104, 0x105]) assert.ok(!writes.some((w) => w.reg === reg), `wrote ${reg.toString(16)}h`);
  assert.equal(writes.filter((w) => w.reg === 0xbd).length, 1);
  // Channel 2's seven voices reach 6 to 8, in bank 1.
  for (const v of [6, 7, 8]) assert.ok(writes.some((w) => w.reg === (0x1b0 | v) && w.val & 0x20), `voice ${v} keyed on`);
  // Nothing is left sounding at the end.
  const keys = new Map();
  for (const w of writes) if ((w.reg & 0xf0) === 0xb0) keys.set(w.reg, w.val & 0x20);
  assert.deepEqual([...keys.values()].filter(Boolean), []);
  // No write repeats the value its register already holds.
  const last = new Map();
  for (const w of writes) { assert.notEqual(last.get(w.reg), w.val); last.set(w.reg, w.val); }
});

test('adlibWrites: pitch, key and level from the driver tables, and a restart keys off first', () => {
  const at = (writes, tick, reg) => writes.filter((w) => w.tick === tick && w.reg === reg).map((w) => w.val);
  const snd = sound([channel(1, [
    [0, 0xb1, 75, 1], [0, 0xc1, 1], [0, 0x91, 69, 100], // program 1 is FM
    [10, 0xe1, 0x00, 0x48], // bend up 1,024: 6 quarter-semitone steps
    [20, 0x81, 69, 0], [25, 0xe1, 0x00, 0x40],
    [30, 0xc1, 2], [30, 0x91, 69, 100], // program 2 is additive
    [35, 0x91, 69, 100], [40, 0x81, 69, 0],
  ])]);
  const { writes } = adlibWrites(snd, patches(), tables());
  // The start keys every voice off (00h). Then index 69 × 4 = 276: F-number 100h + 276 = 214h,
  // block 276 / 64 = 4. B0h = key-on, block, F-number high.
  assert.deepEqual(at(writes, 0, 0xa0), [0x00, 0x14]);
  assert.deepEqual(at(writes, 0, 0xb0), [0x00, 0x20 | (4 << 2) | 0x02]);
  // Carrier: TL 10 (63 - 10 = 53), KSL 1. Volume 63, velocity 100 / 2 = 50: index ((64 × 51) >> 6) ×
  // 16 >> 4, less 1 = 50; the straight curve gives 50. 63 - (53 × 50) / 63 = 21, with KSL 1 << 6.
  assert.deepEqual(at(writes, 0, 0x43), [0x40 | 10, 0x40 | 21]);
  // An FM instrument leaves the modulator's level as loaded: TL 21 (20 + 1).
  assert.deepEqual(at(writes, 0, 0x40), [21]);
  // C0h: feedback 1, connection 0 (FM), and OPL3's left and right.
  assert.deepEqual(at(writes, 0, 0xc0), [0x30 | (1 << 1)]);
  // The bend moves the index to 282 (21Ah); the key stays on.
  assert.deepEqual(at(writes, 10, 0xa0), [0x1a]);
  assert.deepEqual(at(writes, 10, 0xb0), []);
  assert.deepEqual(at(writes, 20, 0xb0), [(4 << 2) | 0x02]);
  // Program 2 is additive: the modulator is scaled too. TL 22 (41): 63 - (41 × 50) / 63 = 31.
  assert.deepEqual(at(writes, 30, 0x40), [22, 31]);
  assert.deepEqual(at(writes, 30, 0xc0), [0x30 | (2 << 1) | 1]);
  // The same note again keys off, then on, in the same tick.
  assert.deepEqual(at(writes, 35, 0xb0), [(4 << 2) | 0x02, 0x20 | (4 << 2) | 0x02]);
});

test('encodeWrites and decodeWrites: 1,024ths, the bank bit, a long gap split with BDh', () => {
  const writes = [{ tick: 0, reg: 0xbd, val: 0 }, { tick: 60, reg: 0x1a6, val: 5 }, { tick: 2400, reg: 0x40, val: 1 }];
  const buf = encodeWrites(writes, { end: 2460 });
  assert.equal(buf.toString('latin1', 0, 4), 'RBW\x1a');
  assert.equal(buf.readUInt16LE(6), 16);
  const back = decodeWrites(buf);
  assert.equal(back.length, 41984);
  assert.deepEqual(back.writes, [
    { time: 0, reg: 0xbd, val: 0 },
    { time: 1024, reg: 0x1a6, val: 5 },
    { time: 1024 + 32767, reg: 0xbd, val: 0 },
    { time: 40960, reg: 0x40, val: 1 },
  ]);
  assert.equal(buf.readUInt32LE(12), 4);
  assert.throws(() => encodeWrites([writes[1], writes[0]], { end: 60 }), /time order/);
  assert.throws(() => encodeWrites([{ tick: 2400, reg: 0x40, val: 1 }], { end: 2400 }), /BDh/);
  assert.throws(() => decodeWrites(Buffer.from('nope')), /not an RBW/);
});

test('readAdlDriver: the tables where ADL.DRV keeps them, and another size or shape refused', () => {
  assert.deepEqual(readAdlDriver(driver()), tables());
  assert.throws(() => readAdlDriver(driver(tables(), 8000)), /8000 bytes/);
  const falling = tables();
  falling.volume[10] = 0;
  assert.throws(() => readAdlDriver(driver(falling)), /volume curve/);
  const high = tables();
  high.block[200] = 9;
  assert.throws(() => readAdlDriver(driver(high)), /block table/);
});

test('to-writes.mjs: a write list from a game zip, refused inside the repository', () => {
  const dir = makeTempDir();
  try {
    const zip = path.join(dir, 'GAME.zip');
    fs.writeFileSync(zip, gameZip(voiceTrack()));
    const out = path.join(dir, 'out', 'SND001.RBW');
    const r = run([zip, '1', out, '--dump', '3']);
    assert.equal(r.code, 0, r.err);
    assert.match(r.out, /sound 1: 17 notes written; 5 play to their end, 8 are cut short, 3 never sound, 1 out of range/);
    assert.match(r.out, / {4}0\.000 s {2}0:BDh = 00h/);
    const back = decodeWrites(fs.readFileSync(out));
    assert.equal(back.length, Math.round((80 * 1024) / 60));
    assert.ok(back.writes.every((w) => allowed().has(w.reg)));

    const inside = run([zip, '1', path.join(repo, 'SND001.RBW')]);
    assert.equal(inside.code, 2);
    assert.match(inside.err, /inside the repository/);
    assert.ok(!fs.existsSync(path.join(repo, 'SND001.RBW')));

    fs.writeFileSync(zip, gameZip(voiceTrack(), { drv: driver(tables(), 8000) }));
    const odd = run([zip, '1', out]);
    assert.equal(odd.code, 1);
    assert.match(odd.err, /known only in the 8070-byte version/);
  } finally {
    removeDir(dir);
  }
});
