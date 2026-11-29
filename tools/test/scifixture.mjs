// Made-up SCI1 game content for the extraction skill's tests, built at test time: a sound with an
// AdLib track, an AdLib bank, an ADL.DRV-sized driver holding made-up tables, and a game zip holding
// them. Nothing here comes from a game.
import { writeZip } from '../lib/zip.mjs';

const DATE = new Date(2026, 0, 1);

/** One channel's data from [tick, ...event bytes] entries (any order): header, deltas, events, FCh. */
export function channel(ch, events, { header1 = 0x01 } = {}) {
  const bytes = [ch, header1];
  let at = 0;
  for (const [tick, ...ev] of [...events].sort((a, b) => a[0] - b[0])) {
    let gap = tick - at;
    while (gap >= 240) { bytes.push(0xf8); gap -= 240; }
    bytes.push(gap, ...ev);
    at = tick;
  }
  bytes.push(0xfc);
  return Buffer.from(bytes);
}

/** A sound resource with one track of the given type (AdLib is 00h) over the given channel data. */
export function sound(channels, { type = 0x00 } = {}) {
  const head = 1 + 6 * channels.length + 2;
  const parts = [];
  const list = [type];
  let off = head;
  for (const c of channels) {
    list.push(0, 0, off & 0xff, off >> 8, c.length & 0xff, c.length >> 8);
    parts.push(c);
    off += c.length;
  }
  list.push(0xff, 0xff);
  return Buffer.concat([Buffer.from(list), ...parts]);
}

/** A 28-byte instrument: 13 parameters per operator (KSL, MULT, FB, AR, SL, EG, DR, RR, TL, AM, VIB, KSR, CON), then the two waves. */
export function instrument({ op1 = {}, op2 = {}, w1 = 0, w2 = 0 } = {}) {
  const op = (o) => [o.ksl ?? 0, o.mult ?? 1, o.fb ?? 0, o.ar ?? 15, o.sl ?? 0, o.eg ?? 1, o.dr ?? 0, o.rr ?? 5, o.tl ?? 0,
    o.am ?? 0, o.vib ?? 0, o.ksr ?? 0, o.con ?? 0];
  return Buffer.from([...op(op1), ...op(op2), w1, w2]);
}

/** Program n's instrument in the made-up bank: odd programs FM, even ones additive. */
export const bankInstrument = (n) => instrument({
  op1: { tl: 20 + (n % 40), fb: n % 8, con: n % 2, mult: n % 16 },
  op2: { tl: 10, ksl: 1 },
  w1: n % 4,
  w2: (n + 1) % 4,
});

/** Patch 3's body: 48 instruments, AB CD, 48 more. */
export function bank() {
  const recs = Array.from({ length: 96 }, (_, n) => bankInstrument(n));
  return Buffer.concat([...recs.slice(0, 48), Buffer.from([0xab, 0xcd]), ...recs.slice(48)]);
}

/** Made-up driver tables in ADL.DRV's shape: a block per 64 steps, rising F-numbers, straight curves. */
export function tables() {
  return {
    block: Array.from({ length: 508 }, (_, i) => Math.min(7, Math.floor(i / 64))),
    fnum: Array.from({ length: 508 }, (_, i) => 0x100 + i),
    velocity: Array.from({ length: 64 }, (_, i) => i),
    volume: Array.from({ length: 64 }, (_, i) => i),
  };
}

/** An 8,070-byte file with those tables where ADL.DRV keeps them. */
export function driver(t = tables(), size = 8070) {
  const b = Buffer.alloc(size);
  t.block.forEach((v, i) => { b[0x39 + i] = v; });
  t.fnum.forEach((v, i) => b.writeUInt16LE(v, 0x236 + 2 * i));
  t.velocity.forEach((v, i) => { b[0x630 + i] = v; });
  t.volume.forEach((v, i) => { b[0x670 + i] = v; });
  return b;
}

/** An SCI1 RESOURCE.MAP and RESOURCE.000 holding the given resources ({ type, num, body }), stored raw. */
export function resources(list) {
  const types = [...new Set(list.map((r) => r.type))].sort((a, b) => a - b);
  const vol = [];
  let at = 0;
  const where = new Map();
  for (const r of list) {
    const h = Buffer.alloc(9);
    h[0] = r.type;
    h.writeUInt16LE(r.num, 1);
    h.writeUInt16LE(r.body.length + 4, 3);
    h.writeUInt16LE(r.body.length, 5);
    h.writeUInt16LE(0, 7);
    where.set(r, at);
    vol.push(h, r.body);
    at += 9 + r.body.length;
  }
  const dir = [];
  const entries = [];
  let off = 3 * (types.length + 1);
  for (const t of types) {
    dir.push(t, off & 0xff, off >> 8);
    for (const r of list.filter((x) => x.type === t)) {
      const e = Buffer.alloc(6);
      e.writeUInt16LE(r.num, 0);
      e.writeUInt32LE(where.get(r), 2);
      entries.push(e);
      off += 6;
    }
  }
  dir.push(0xff, off & 0xff, off >> 8);
  return { map: Buffer.concat([Buffer.from(dir), ...entries]), vol: Buffer.concat(vol) };
}

/** A game zip: GAME/RESOURCE.MAP, GAME/RESOURCE.000 (sound 1 and patch 3) and GAME/ADL.DRV. */
export function gameZip(snd, { drv = driver(), patch = bank() } = {}) {
  const { map, vol } = resources([{ type: 0x84, num: 1, body: snd }, { type: 0x89, num: 3, body: patch }]);
  return writeZip([
    { name: 'GAME/RESOURCE.MAP', bytes: map, date: DATE },
    { name: 'GAME/RESOURCE.000', bytes: vol, date: DATE },
    { name: 'GAME/ADL.DRV', bytes: drv, date: DATE },
  ]);
}

/**
 * A track that exercises the voice rules: channel 1 owns 2 voices, channel 2 asks for 8 (gets 7, one
 * waits), channel 3 waits for 1, channel 4 owns none, channel 15 sends a loop point, and one channel
 * holds a sample. Then channel 2 drops to 2 voices, which cuts notes and hands channel 3 its voice.
 */
export function voiceTrack() {
  const on = (ch, n, v = 100) => [0x90 | ch, n, v];
  const off = (ch, n) => [0x80 | ch, n, 0];
  return sound([
    channel(1, [
      [0, 0xc1, 1], [0, 0xb1, 75, 2], [0, ...on(1, 60)], [0, ...on(1, 64)], [0, ...on(1, 67)],
      [10, ...on(1, 72)], [20, ...off(1, 64)], [30, ...on(1, 64)], [31, ...on(1, 64)], [40, ...on(1, 5)],
      [60, ...off(1, 60)], [60, ...off(1, 72)], [60, ...off(1, 64)],
    ]),
    channel(2, [
      [0, 0xc2, 2], [0, 0xb2, 75, 8],
      ...[50, 52, 53, 55, 57, 59, 61].map((n) => [1, ...on(2, n)]),
      [5, 0xe2, 0x00, 0x50], [6, 0xb2, 7, 100], [40, 0xb2, 75, 2],
      ...[50, 52, 53, 55, 57, 59, 61].map((n) => [70, ...off(2, n)]),
    ]),
    channel(3, [[0, 0xc3, 3], [0, 0xb3, 75, 1], [5, ...on(3, 64)], [50, ...on(3, 64)], [80, ...off(3, 64)]]),
    channel(4, [[0, 0xb4, 75, 0], [5, ...on(4, 64)], [6, ...off(4, 64)]]),
    channel(15, [[0, 0xcf, 127]]),
    Buffer.from([0xfe, 0x00, 0x11, 0x22]),
  ]);
}
