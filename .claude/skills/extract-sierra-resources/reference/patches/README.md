# Patches

> The AdLib instrument bank (SCI0 patch 3), its layout, and conversion to ReBeep `.RBP` files. Personal study only.

## What's here

| Path | Role |
|---|---|
| `inspect-patch.mjs` | Prints the instrument count, the separator, and each field's range across a bank |
| `to-rbp.mjs` | Writes one `.RBP` per instrument, then parses each file back and checks it |
| `../../lib/sci.mjs` | `ADLIB` (field offsets) and `readAdlibPatch` (splits the bank into instruments) |

## Run

```
node "<skill>/reference/patches/inspect-patch.mjs" "<scratch>\<game>-out\patch-003.bin"
node "<skill>/reference/patches/to-rbp.mjs" "<scratch>\<game>-out\patch-003.bin" "<scratch>\<game>-rbp" SQ3
```

The prefix is 1-4 characters with at least one letter. Files are named `SQ3-000.RBP`, `SQ3-001.RBP` and so on.
The output is CRLF text, as `.RBP` requires.

## Layout (SCI Wiki spec)

- Each instrument is 28 bytes and describes one voice with two operators. Operator 1 is the modulator and operator 2 the carrier when the algorithm is FM.
- A block holds 48 instruments. An `AB CD` separator may follow it, then a second block of 48.
- Space Quest III has 96 instruments (two blocks). King's Quest IV has 48 (one block). The Space Quest I remake (SCI1) has 96, laid out as Space Quest III's.
- Bytes `0x0f` and `0x19` are unused.

## Mapping to `.RBP`

| SCI field | `.RBP` key | Conversion |
|---|---|---|
| AR, DR, RR, MULT, WAVE | AR, DR, RR, MULT, WAVE | as is |
| sustain level | SL | 15 − value |
| amplitude | OL | 63 − value |
| key scaling | KSL | register bits 0, 1, 2, 3 map to file 0, 2, 1, 3 |
| AM, VIB, EGT, KSR | TREM, VIB, SUS, KSR | as is |
| algorithm | CONNECTION | 1 is FM, 0 is AM |
| feedback | FEEDBACK | as is |

Every file has `OCTAVE=4`, the game's own pitch.

## Confirmed, skipped, not checked

- **Read in the Space Quest I remake's `ADL.DRV` (SCI1), as data.** Each operator's 13 bytes are the AdLib SDK's operator parameters, in the order of the offsets table, written straight to the registers: amplitude as the total level (attenuation, `40h`), sustain as the register nibble (`80h`), KSL as the register's two bits (`40h`). A non-zero algorithm byte clears the connection bit (`C0h`), so 1 is FM with operator 1 modulating operator 2. No SCI0 driver has been checked; Space Quest III's and King's Quest IV's levels look the same (carrier louder than modulator in FM records: mean amplitude 2.9 against 13.6, and 1.3 against 18.2).
- **At play time** the driver rescales the carrier's level, and the modulator's when the algorithm byte is 0, by a volume made from the channel volume, the note's velocity and a master volume. It is OPL2 only: it writes no second register bank, so a pan has no effect.
- **Skipped:** all-zero instruments, algorithm values above 1, and feedback above 7. King's Quest IV slots 1, 3 and 4 have high bits set in the feedback byte, so they are not written.
- **Not checked:** whether any file sounds right. The script checks the format rules and that the mapping loses nothing. No ReBeep parser has read the output yet.

## Pitfalls

- The output is derived from game data. Write it to a scratch folder, never into the repo, and don't ship it until the license question is settled. To have a bank on every lab VM's D:, put its folder in `~/.rebeep/media/patches/` ([the lab's patch set](../../../rebeep-dev/references/patches.md)).
- The first two bytes of the Space Quest III bank are instrument data, not a header.

## Related

- [SKILL.md](../../SKILL.md): ground rules and status.
- [unpack](../unpack/README.md): produces the decoded `patch-003.bin`.
