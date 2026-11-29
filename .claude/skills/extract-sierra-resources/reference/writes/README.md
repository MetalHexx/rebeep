# Writes

> An SCI1 sound's AdLib track as the timed register writes the game's own AdLib driver makes: a
> `.RBW` write list for `RBPLAYER`. Personal study only: the output stays out of any repository.

## What's here

| Path | Role |
|---|---|
| `to-writes.mjs` | Reads the game's zip in memory and writes the `.RBW` |
| `../../lib/adl.mjs` · `writes.mjs` · `sci1.mjs` | The driver copy (`readAdlDriver`, `adlibWrites`) · the layout (`encodeWrites`, `decodeWrites`) · SCI1 (`openSci1`, `soundTracks`, `channelEvents`) |
| `tools/test/sierra-writes.test.mjs` | The tests, on a made-up game built at test time (`tools/test/scifixture.mjs`) |

## Run

```
node "<skill>/reference/writes/to-writes.mjs" "<game>.zip" 1 "<scratch>\SND001.RBW" [--dump 40]
```

It prints each note's fate (full, cut short, never sounds), the write count, the length and the
size. `--dump` adds the first writes; `--folder` picks the zip folder that holds `RESOURCE.MAP`. It
refuses to write inside the repository.

## What it copies from `ADL.DRV`

Read as data from the Space Quest I remake's 8,070-byte driver; another size is refused (the offsets
are in `lib/adl.mjs`). The tables and curves are read from the game's own driver each time, never
kept. On sound 1, the note fates match an independent replay of the same voice rules exactly.
- **Voices:** nine. Controller 75 sets how many a channel owns. A note takes its channel's next free
  voice, round-robin, or else cuts the one sounding longest; a channel with none drops it.
- **Pitch:** block and F-number tables, indexed by note × 4 plus bend steps (quarter semitones).
  Equal temperament at A ≈ 437.7 Hz.
- **Volume:** controller 7 and the velocity, both halved, through the driver's two curves to the
  carrier's level, and the modulator's when the instrument is additive.
- **Instruments:** patch 3's records straight into the registers, as the patches README describes.

## The output

- **Channels:** voice `v` on OPL3 channel `v`, bank 0 for 0 to 5 and bank 1 for 6 to 8, the nine
  ReBeep never uses. `C0h` gets OPL3's left and right bits.
- **Left out:** the chip-wide registers but `BDh` (`01h`, `08h`, `104h` and `105h` belong to the
  player and ReBeep), and any write that wouldn't change a register.
- **Times:** 60ths of a second become 1,024ths, rounded from the start, so they never drift. No
  loop: every voice still sounding is keyed off at the end.

## The `.RBW` layout (version 1, little-endian)

| Offset | Size | Holds |
|---|---|---|
| 0 | 4 | `RBW` then `1Ah` |
| 4 · 6 | 2 · 2 | Version, 1 · header size, 16 |
| 8 · 12 | 4 · 4 | Length, in 1,024ths of a second · record count |
| 16 | 4 each | Records: the delay since the previous write (bits 0-14, in 1,024ths), the bank (bit 15), the register, the value |

A gap over 32,767 ticks is split by writing `BDh` again with the value it holds. `RBPLAYER.COM`
(`src/player/`, dev-only) plays it: `RBPLAYER D:\<folder>\SND001.RBW`, then `/P`. `/W` waits for the
end (a key stops it), `/S` stops, and `/U` prints the play time and unloads.

**Not known:** what the interpreter adds (the channel header's second byte, or voice requests of its
own), and the order it plays channels within a tick, taken here as the track's order.
