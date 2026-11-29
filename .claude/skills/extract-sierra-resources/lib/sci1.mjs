// Shared SCI1 code: read a game's resources from its zip in memory (nothing is extracted to disk),
// and split a sound into its device tracks and channel events. Checked on the Space Quest I remake.
// openSci1(zip, folder?) → { folder, entries, decode(e), find(type, num), file(name) }.
import { readZipFile } from '../../../../tools/lib/zip.mjs';
import { huffSci } from './sci.mjs';

// LZW1 (SCI1 method 2): MSB-first codes, width 9 to 12, reset 100h, end 101h, first slot 102h.
export function lzw1(buf, size) {
  const out = Buffer.alloc(size);
  const data = new Uint8Array(4096);
  const next = new Uint16Array(4096);
  let w = 0, bit = 0, width = 9, cur = 0x102, end = 0x1ff, first = true, last = 0, lastChar = 0;
  while (w < size && bit + width <= buf.length * 8) {
    let code = 0;
    for (let i = 0; i < width; i++, bit++) code = (code << 1) | ((buf[bit >> 3] >> (7 - (bit & 7))) & 1);
    if (code === 0x101) break;
    if (code === 0x100) { width = 9; cur = 0x102; end = 0x1ff; first = true; continue; }
    if (first) { last = code; lastChar = code & 0xff; out[w++] = lastChar; first = false; continue; }
    const stack = [];
    let t = code;
    if (t >= cur) { t = last; stack.push(lastChar); }
    while (t > 0xff) { stack.push(data[t]); t = next[t]; }
    lastChar = t;
    stack.push(t);
    while (stack.length && w < size) out[w++] = stack.pop();
    if (cur <= end) {
      data[cur] = lastChar; next[cur] = last; cur++;
      if (cur === end && width < 12) { width++; end = (end << 1) + 1; }
    }
    last = code;
  }
  return { ok: w === size, out };
}

// `folder` picks the zip folder that holds RESOURCE.MAP; by default the first one found one level down.
export function openSci1(zipFile, folder) {
  const all = readZipFile(zipFile).entries.filter((e) => !e.isDir);
  if (folder === undefined) {
    const mapEntry = all.find((e) => /^[^/]+\/RESOURCE\.MAP$/i.test(e.name));
    if (!mapEntry) throw new Error('no RESOURCE.MAP one folder down in the zip');
    folder = mapEntry.name.slice(0, mapEntry.name.lastIndexOf('/'));
  }
  const files = new Map();
  for (const e of all) {
    const slash = e.name.lastIndexOf('/');
    if (e.name.slice(0, Math.max(slash, 0)) === folder) files.set(e.name.slice(slash + 1).toUpperCase(), e);
  }
  const cache = new Map();
  const file = (name) => {
    const key = name.toUpperCase();
    if (!files.has(key)) throw new Error(`${name} not in ${folder}/`);
    if (!cache.has(key)) cache.set(key, files.get(key).read());
    return cache.get(key);
  };

  // The map: (type, offset) pairs ending in type FFh, then 6-byte entries: the number, then the
  // volume in the top 4 bits and the offset in the low 28.
  const map = file('RESOURCE.MAP');
  const dirs = [];
  for (let p = 0; p + 3 <= map.length; p += 3) {
    dirs.push({ type: map[p], off: map.readUInt16LE(p + 1) });
    if (map[p] === 0xff) break;
  }
  const entries = [];
  for (let i = 0; i < dirs.length - 1; i++) {
    if (dirs[i + 1].off > map.length) throw new Error('map directory points past the map');
    for (let p = dirs[i].off; p + 6 <= dirs[i + 1].off; p += 6) {
      const v = map.readUInt32LE(p + 2);
      entries.push({ type: dirs[i].type, num: map.readUInt16LE(p), vol: v >>> 28, off: v & 0x0fffffff });
    }
  }

  // Each resource: a 9-byte header (type, number, packed size + 4, size, method), then its body.
  function decode(e) {
    const v = file(`RESOURCE.${String(e.vol).padStart(3, '0')}`);
    if (e.off + 9 > v.length) return { ok: false, why: 'offset past the volume' };
    const type = v[e.off], num = v.readUInt16LE(e.off + 1);
    const packed = v.readUInt16LE(e.off + 3), size = v.readUInt16LE(e.off + 5), method = v.readUInt16LE(e.off + 7);
    if (type !== e.type || num !== e.num) return { ok: false, method, why: 'header mismatch' };
    if (e.off + 9 + packed - 4 > v.length) return { ok: false, method, why: 'body past the volume' };
    const body = v.subarray(e.off + 9, e.off + 9 + packed - 4);
    if (method === 0) return { ok: body.length === size, method, out: Buffer.from(body) };
    if (method === 1) return { ...huffSci(body, size), method };
    if (method === 2) return { ...lzw1(body, size), method };
    return { ok: false, method, why: `method ${method} not supported` };
  }
  const find = (type, num) => {
    const e = entries.find((x) => x.type === type && x.num === num);
    if (!e) throw new Error(`no resource ${type.toString(16)}h ${num}`);
    const r = decode(e);
    if (!r.ok) throw new Error(`resource ${type.toString(16)}h ${num}: ${r.why || 'bad length'}`);
    return r.out;
  };
  return { folder, entries, decode, find, file };
}

// Resource types used here.
export const SCI1 = { sound: 0x84, patch: 0x89 };

// Each device's track in a sound: { type, channels: [{ off, len }] }. AdLib is type 00h.
export function soundTracks(d) {
  let p = d[0] === 0xf0 ? 8 : 0;
  const tracks = [];
  while (d[p] !== 0xff) {
    if (p >= d.length) throw new Error('track list runs past the sound');
    const type = d[p++];
    const channels = [];
    while (d[p] !== 0xff) {
      if (p + 6 > d.length) throw new Error('channel list runs past the sound');
      channels.push({ off: d.readUInt16LE(p + 2), len: d.readUInt16LE(p + 4) });
      p += 6;
    }
    p++;
    tracks.push({ type, channels });
  }
  return tracks;
}

// A channel's events: { ch, header, events: [{ tick, status, data }], end }. Ticks are 60ths of a
// second. Delta F8h adds 240 ticks, FCh ends the channel, running status applies.
export function channelEvents(d, { off, len }) {
  if (off + len > d.length || len < 2) throw new Error('channel outside the resource');
  const ev = d.subarray(off + 2, off + len);
  const events = [];
  let q = 0, tick = 0, status = 0;
  while (q < ev.length) {
    while (ev[q] === 0xf8) { tick += 240; q++; }
    if (q >= ev.length || ev[q] === 0xfc) break;
    tick += ev[q++];
    if (q >= ev.length || ev[q] === 0xfc) break;
    if (ev[q] & 0x80) status = ev[q++];
    if (status === 0xf0) { const s = q; while (q < ev.length && ev[q++] !== 0xf7); events.push({ tick, status, data: [...ev.subarray(s, q)] }); continue; }
    const n = (status & 0xf0) === 0xc0 || (status & 0xf0) === 0xd0 ? 1 : 2;
    events.push({ tick, status, data: [...ev.subarray(q, q + n)] });
    q += n;
  }
  return { ch: d[off] & 0x0f, header: [d[off], d[off + 1]], events, end: tick };
}
