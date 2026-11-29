// The write list RBPLAYER plays (.RBW): timed OPL3 register writes, nothing else. Version 1, little-endian:
//   header, 16 bytes: the mark "RBW" 1Ah, the version (word, 1), the header's size (word, 16), the
//     length (dword, 1,024ths of a second from the start to the end of the sound), the record count
//     (dword).
//   records, 4 bytes each: the delay since the previous write (word: bits 0-14 in 1,024ths of a
//     second, bit 15 the register bank), the register (byte), the value (byte).
// A gap longer than the delay field holds is split by writing BDh again with the value it already has.
export const RBW = { mark: 'RBW\x1a', version: 1, header: 16, record: 4, rate: 1024, maxDelay: 0x7fff };

const toRate = (tick, from) => Math.round((tick * RBW.rate) / from);

/** writes: [{ tick, reg, val }] in time order, reg with the bank in bit 8; `from` is ticks a second. */
export function encodeWrites(writes, { end, from = 60 }) {
  const recs = [];
  let at = 0;
  let bd = null; // BDh's value, for splitting long gaps
  for (const w of writes) {
    if (w.reg < 0 || w.reg > 0x1ff || w.val < 0 || w.val > 0xff) throw new Error(`bad write ${w.reg}: ${w.val}`);
    const t = toRate(w.tick, from);
    if (t < at) throw new Error('writes out of time order');
    while (t - at > RBW.maxDelay) {
      if (bd === null) throw new Error('a gap too long to split before BDh is first written');
      recs.push([RBW.maxDelay, 0xbd, bd]);
      at += RBW.maxDelay;
    }
    recs.push([(t - at) | ((w.reg & 0x100) << 7), w.reg & 0xff, w.val]);
    at = t;
    if (w.reg === 0xbd) bd = w.val;
  }
  const length = Math.max(at, toRate(end, from));
  const buf = Buffer.alloc(RBW.header + recs.length * RBW.record);
  buf.write(RBW.mark, 0, 'latin1');
  buf.writeUInt16LE(RBW.version, 4);
  buf.writeUInt16LE(RBW.header, 6);
  buf.writeUInt32LE(length, 8);
  buf.writeUInt32LE(recs.length, 12);
  recs.forEach(([d, r, v], i) => {
    const p = RBW.header + i * RBW.record;
    buf.writeUInt16LE(d, p);
    buf[p + 2] = r;
    buf[p + 3] = v;
  });
  return buf;
}

/** { version, length, writes: [{ time, reg, val }] }: times in 1,024ths from the start, reg with the bank in bit 8. */
export function decodeWrites(buf) {
  if (buf.length < RBW.header || buf.toString('latin1', 0, 4) !== RBW.mark) throw new Error('not an RBW write list');
  const version = buf.readUInt16LE(4), header = buf.readUInt16LE(6);
  const length = buf.readUInt32LE(8), count = buf.readUInt32LE(12);
  if (version !== RBW.version) throw new Error(`RBW version ${version} isn't known`);
  if (header + count * RBW.record !== buf.length) throw new Error('the record count doesn\'t match the file');
  const writes = [];
  let time = 0;
  for (let i = 0; i < count; i++) {
    const p = header + i * RBW.record;
    const d = buf.readUInt16LE(p);
    time += d & RBW.maxDelay;
    writes.push({ time, reg: ((d >> 7) & 0x100) | buf[p + 2], val: buf[p + 3] });
  }
  return { version, length, writes };
}
