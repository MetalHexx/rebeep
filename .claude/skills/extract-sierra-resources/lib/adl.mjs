// A copy of the Space Quest I remake's AdLib driver (ADL.DRV, SCI1), written from reading it as data.
// It turns a sound's AdLib track into the register writes the driver makes: nine voices, the
// arrangement's voice requests (controller 75), the driver's cutting rule, its volume and pitch.
// Offsets in the comments are into ADL.DRV. The tables it needs are read from the game's own driver
// at preparation time (readAdlDriver), never kept.
//
// Voice v plays on OPL3 channel v: bank 0 for voices 0-5, bank 1 for 6-8. Those nine are the
// channels ReBeep never uses. Registers carry the bank in bit 8 (100h).
import { ADLIB } from './sci.mjs';
import { soundTracks, channelEvents } from './sci1.mjs';

// Where the tables sit, in the one driver version read (8,070 bytes).
export const ADL_DRV = { size: 8070, block: 0x39, fnum: 0x236, velocity: 0x630, volume: 0x670, steps: 508, curve: 64 };

// The pitch tables (block bytes, F-number words, one entry per quarter semitone) and the two
// volume curves, checked for the shapes the driver's code relies on.
export function readAdlDriver(buf) {
  if (buf.length !== ADL_DRV.size) {
    throw new Error(`ADL.DRV is ${buf.length} bytes: its tables are known only in the ${ADL_DRV.size}-byte version`);
  }
  const bytes = (at, n) => [...buf.subarray(at, at + n)];
  const drv = {
    block: bytes(ADL_DRV.block, ADL_DRV.steps),
    fnum: Array.from({ length: ADL_DRV.steps }, (_, i) => buf.readUInt16LE(ADL_DRV.fnum + 2 * i)),
    velocity: bytes(ADL_DRV.velocity, ADL_DRV.curve),
    volume: bytes(ADL_DRV.volume, ADL_DRV.curve),
  };
  checkDriver(drv);
  return drv;
}

export function checkDriver(drv) {
  const bad = (what) => { throw new Error(`ADL.DRV's ${what} isn't the shape expected`); };
  if (drv.block.length !== ADL_DRV.steps || drv.fnum.length !== ADL_DRV.steps) bad('pitch tables');
  if (drv.fnum.some((f) => f > 0x3ff) || drv.block.some((b) => b > 15)) bad('pitch tables');
  for (let i = 49; i < 432; i++) if (drv.block[i] < drv.block[i - 1] || drv.block[i] > 7) bad('block table');
  for (const k of ['velocity', 'volume']) {
    const c = drv[k];
    if (c.length !== ADL_DRV.curve || c.some((v, i) => v > 63 || (i && v < c[i - 1]))) bad(`${k} curve`);
  }
}

// Each voice's modulator offset; its carrier's is 3 more.
const OP = [0x00, 0x01, 0x02, 0x08, 0x09, 0x0a, 0x10, 0x11, 0x12];
export const VOICES = 9;
export const voiceBank = (v) => (v < 6 ? 0 : 1);

/**
 * The driver's writes for a decoded sound. `bank` is the AdLib bank's records (readAdlibPatch), `drv`
 * the driver's tables. Returns { writes: [{ tick, reg, val }], end, notes, channels }: ticks are the
 * driver's (60 a second); a write that wouldn't change a register is left out. `notes` counts each
 * note-on's fate, as an independent replay of the voice rules does: full, cut (short), dropped (never sounds), range.
 */
export function adlibWrites(sound, bank, drv) {
  checkDriver(drv);
  const fm = soundTracks(sound).find((t) => t.type === 0x00);
  if (!fm) throw new Error('the sound has no AdLib track (type 00h)');
  // Channels starting FEh hold a digitized sample, not notes.
  const chans = fm.channels.filter((c) => sound[c.off] !== 0xfe).map((c) => channelEvents(sound, c));
  // Within a tick, in the track's channel order, each channel's events as it holds them.
  const evs = [];
  chans.forEach((x, order) => x.events.forEach((ev, i) => evs.push({ ...ev, ch: x.ch, order, i })));
  evs.sort((a, b) => a.tick - b.tick || a.order - b.order || a.i - b.i);
  const end = Math.max(0, ...chans.map((x) => x.end));

  // The chip, through a copy of what was last written to each register.
  const writes = [];
  const shadow = new Map();
  let now = 0;
  const out = (reg, val) => {
    val &= 0xff;
    if (shadow.get(reg) === val) return;
    shadow.set(reg, val);
    writes.push({ tick: now, reg, val });
  };
  // A voice's register: a channel register (op undefined), or an operator's (0 modulator, 1 carrier).
  const reg = (v, base, op) => (voiceBank(v) << 8) | (op === undefined ? base + v : base + OP[v] + 3 * op);

  // The driver's state, as it starts (6B3h programs, 6C3h volumes, 703h bends, 6E3h sustain, 733h owners).
  const master = 15; // 6B2h, set to 15 when the bank loads
  const C = Array.from({ length: 16 }, () => ({ prog: 0, vol: 63, bend: 0x2000, sustain: 0 }));
  const V = Array.from({ length: VOICES }, () => ({
    owner: -1, note: -1, age: 0, id: -1, vel: 0, prog: -1, sustained: false, both: false, mod: null, car: null,
  }));
  const pending = new Array(16).fill(0); // 6F3h: voices asked for and not yet granted
  const last = new Array(16).fill(0); // the round-robin's place, per channel
  const notes = [];

  // 18ABh: a voice's pitch, key and level. A pitch past the tables (1958h) writes nothing.
  function play(v, note, key) {
    const x = V[v];
    x.note = note;
    const c = C[x.owner];
    const d = c.bend - 0x2000;
    const steps = Math.floor(Math.abs(d) / 170) & 0xff;
    const idx = note * 4 + (d > 0 ? steps : -steps);
    if (note < 0 || idx < 0 || idx >= ADL_DRV.steps) return;
    const f = drv.fnum[idx];
    out(reg(v, 0xa0), f & 0xff);
    out(reg(v, 0xb0), ((((key << 3) | drv.block[idx]) << 2) & 0xff) | (f >> 8));
    let i = (((c.vol + 1) * ((drv.velocity[x.vel] + 1) & 0xff)) >> 6) & 0xff;
    i = ((i * (master + 1)) >> 4) & 0xff;
    if (i) i--;
    level(v, drv.volume[i]);
  }
  // 19B2h: the carrier's level, and the modulator's when the instrument is additive.
  function level(v, k) {
    const x = V[v];
    const lv = (o) => (((63 - Math.floor((k * o.att) / 63)) & 0xff) | ((o.ksl << 6) & 0xff)) & 0xff;
    out(reg(v, 0x40, 1), lv(x.car));
    if (x.both) out(reg(v, 0x40, 0), lv(x.mod));
  }
  // 1A4Eh and 1C69h: load an instrument. BDh and 08h, which the driver rewrites here, never change.
  function load(v, prog) {
    const r = bank[prog];
    if (!r) throw new Error(`program ${prog} is past the bank's ${bank.length} instruments`);
    const x = V[v];
    x.both = r[ADLIB.algorithm] === 0;
    x.mod = { ksl: r[ADLIB.op1.ksl], att: (63 - r[ADLIB.op1.amp]) & 0xff };
    x.car = { ksl: r[ADLIB.op2.ksl], att: (63 - r[ADLIB.op2.amp]) & 0xff };
    operator(v, 0, r.subarray(0, 13), r[ADLIB.op1.wave]);
    operator(v, 1, r.subarray(13, 26), r[ADLIB.op2.wave]);
  }
  // One operator's 13 parameters: KSL, MULT, FB, AR, SL, EG, DR, RR, TL, AM, VIB, KSR, CON.
  function operator(v, op, p, wave) {
    out(reg(v, 0x40, op), (p[0] << 6) | (p[8] & 0x3f));
    // C0h, from the modulator: feedback, connection 1 when CON is 0, and OPL3's left and right.
    if (op === 0) out(reg(v, 0xc0), (((p[2] << 1) | (p[12] ? 0 : 1)) & 0x0f) | 0x30);
    out(reg(v, 0x60, op), (p[3] << 4) | (p[6] & 0x0f));
    out(reg(v, 0x80, op), (p[4] << 4) | (p[7] & 0x0f));
    out(reg(v, 0x20, op), (p[9] ? 0x80 : 0) | (p[10] ? 0x40 : 0) | (p[5] ? 0x20 : 0) | (p[11] ? 0x10 : 0) | (p[1] & 0x0f));
    out(reg(v, 0xe0, op), wave & 3);
  }
  // 17F9h: start a note on a voice, loading the channel's instrument if the voice holds another.
  function start(v, note, vel, id) {
    const x = V[v];
    x.age = 0;
    x.id = id;
    const prog = C[x.owner].prog;
    if (prog !== x.prog) { x.prog = prog; load(v, prog); }
    x.vel = vel;
    play(v, note, 1);
  }
  // 1865h: key a voice off.
  function stop(v, fate) {
    const x = V[v];
    if (x.note >= 0 && x.id >= 0) notes[x.id].fate = fate;
    x.sustained = false;
    play(v, x.note, 0);
    x.note = -1; x.age = 0; x.id = -1;
  }
  // Every sounding voice of a channel again, after its volume or bend changes (1530h, 1762h, 1799h).
  const refresh = (ch) => V.forEach((x, v) => { if (x.owner === ch && x.note >= 0) play(v, x.note, 1); });

  // Controller 75 (1641h-175Eh): how many voices a channel owns.
  const assign = (ch, n) => {
    for (let v = 0; v < VOICES && n > 0; v++) if (V[v].owner < 0) { V[v].owner = ch; n--; }
    pending[ch] += n;
  };
  const redistribute = () => {
    let free = V.filter((v) => v.owner < 0).length;
    for (let ch = 0; ch < 16 && free > 0; ch++) {
      if (!pending[ch]) continue;
      const give = Math.min(pending[ch], free);
      pending[ch] -= give; free -= give;
      assign(ch, give);
    }
  };
  const voices = (ch, n) => {
    const have = V.filter((v) => v.owner === ch).length + pending[ch];
    if (n > have) assign(ch, n - have);
    else if (n < have) {
      let k = have - n;
      const p = Math.min(pending[ch], k); pending[ch] -= p; k -= p;
      for (let v = 0; v < VOICES && k > 0; v++) if (V[v].owner === ch && V[v].note < 0) { V[v].owner = -1; k--; }
      for (let v = 0; v < VOICES && k > 0; v++) if (V[v].owner === ch) { stop(v, 'cut'); V[v].owner = -1; k--; }
      redistribute();
    }
  };

  // The driver's start (1E6Bh, 1B90h), for its nine voices: rhythm off, keys off, sine waves.
  out(0xbd, 0);
  for (let v = 0; v < VOICES; v++) {
    out(reg(v, 0xa0), 0);
    out(reg(v, 0xb0), 0);
    out(reg(v, 0xe0, 0), 0);
    out(reg(v, 0xe0, 1), 0);
  }

  let tick = evs.length ? evs[0].tick : 0;
  for (const ev of evs) {
    // 188Fh, once a tick: sounding voices age.
    while (tick < ev.tick) { for (const v of V) if (v.note >= 0) v.age++; tick++; }
    now = ev.tick;
    const k = ev.status & 0xf0;
    const [a, b] = ev.data;
    if (k === 0xb0 && a === 75) { voices(ev.ch, b); continue; }
    if (ev.ch === 15) continue; // the control channel: cues for the game's scripts, and the loop point
    if (k === 0xc0) { C[ev.ch].prog = a; continue; } // 1522h
    if (k === 0xe0) { C[ev.ch].bend = (b << 7) | a; refresh(ev.ch); continue; } // 1530h
    if (k === 0xb0) {
      // 14D8h: 7 volume, 10 pan (no effect on one chip), 64 sustain, 123 all notes off.
      if (a === 7) { C[ev.ch].vol = b >> 1; refresh(ev.ch); }
      else if (a === 10) refresh(ev.ch);
      else if (a === 64) {
        C[ev.ch].sustain = b;
        if (!b) V.forEach((x, v) => { if (x.owner === ev.ch && x.sustained) stop(v, 'full'); });
      } else if (a === 123) V.forEach((x, v) => { if (x.owner === ev.ch && x.note >= 0) stop(v, 'full'); });
      continue;
    }
    const isOn = k === 0x90 && b > 0;
    const isOff = k === 0x80 || (k === 0x90 && b === 0);
    if (isOff) {
      // 145Ah: the first voice of the channel on that note.
      const v = V.findIndex((x) => x.owner === ev.ch && x.note === a);
      if (v >= 0) { if (C[ev.ch].sustain) V[v].sustained = true; else stop(v, 'full'); }
      continue;
    }
    if (!isOn) continue;
    // 1490h: notes outside 12-107 are ignored; the velocity is halved.
    const id = notes.push({ ch: ev.ch, fate: 'full' }) - 1;
    if (a < 12 || a > 107) { notes[id].fate = 'range'; continue; }
    let v = V.findIndex((x) => x.owner === ev.ch && x.note === a);
    if (v >= 0) stop(v, 'cut');
    else {
      // 15DAh: the channel's own voices, round-robin: a free one, or else the one sounding longest.
      // None of its own, or all started this tick: the note is dropped.
      let best = -1, age = 0;
      for (let step = 1, c = last[ev.ch]; step <= VOICES; step++) {
        c = (c + 1) % VOICES;
        if (V[c].owner !== ev.ch) continue;
        if (V[c].note < 0) { best = c; age = -1; break; }
        if (V[c].age >= age) { age = V[c].age; best = c; }
      }
      if (best < 0 || age === 0) { notes[id].fate = 'dropped'; continue; }
      if (age > 0) stop(best, 'cut');
      v = best;
      last[ev.ch] = v;
    }
    start(v, a, b >> 1, id);
  }
  // The end: no loop, so every voice still sounding is keyed off.
  now = end;
  V.forEach((x, v) => { if (x.note >= 0) stop(v, 'full'); });

  const channels = {};
  const count = (ch) => (channels[ch] ??= { written: 0, full: 0, cut: 0, dropped: 0, range: 0 });
  const total = { written: 0, full: 0, cut: 0, dropped: 0, range: 0 };
  for (const n of notes) {
    count(n.ch).written++; count(n.ch)[n.fate]++;
    total.written++; total[n.fate]++;
  }
  return { writes, end, notes: total, channels };
}
