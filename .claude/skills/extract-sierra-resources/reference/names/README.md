# Names

> What a game's instruments are called, from its MT-32 bank (patch 1). Personal study only.

## What's here

| Path | Role |
|---|---|
| `names.mjs` | Prints each program's MT-32 timbre and its name |
| `../../lib/sci.mjs` | `MT32` (the bank's layout), `readMt32Bank`, `MT32_PRESETS` (the MT-32's built-in names) |

## Run

```
node "<skill>/reference/names/names.mjs" "<scratch>\<game>-out\patch-001.bin"
node "<skill>/reference/names/names.mjs" "<scratch>\<game>-out\patch-001.bin" 2,3,4,76
```

The second form names only the programs listed: the ones a sound's channels select (their `Cx`
program changes, as `to-midi` writes them).

## Why the MT-32 bank names the AdLib instruments too

- The AdLib bank (patch 3) has no names: 28 bytes of parameters per instrument.
- A sound's AdLib and MT-32 arrangements use the same program number on each channel, so the
  program the MT-32 plays names the AdLib instrument of that number. Checked on sound 1 of the Space
  Quest I remake, where every channel matches.
- A program picks an MT-32 patch, and the patch picks a timbre in one of four groups: preset A,
  preset B (the MT-32's own, 64 each), the bank's own timbres, or rhythm. The bank's own carry a
  10-character name in the bank. The presets' names come from Roland's list in `lib/sci.mjs`, not
  from the game.

## Layout

| Offset | Holds |
|---|---|
| 0, 20, 40 | Three 20-character messages for the MT-32's display |
| 107 | Patch memory for programs 0-47, 8 bytes each: timbre group, timbre number, then tuning, bend range, assign mode, reverb |
| 491 | How many of the bank's own timbres follow, 246 bytes each, the first 10 being the name |
| after them | `AB CD`, patch memory for programs 48-95, `DC BA`, then the rhythm key map |

Checked on the Space Quest I remake (SCI1): 12,953 bytes, 48 timbres of its own, 96 programs, and the
sizes add up exactly. Not yet checked on an SCI0 game.

## Pitfalls

- A name is a label from game data: fine in notes, but the bank itself stays in the scratch folder.
- Each device's track lists the channels it plays, and a sound can give AdLib a channel the MT-32
  track doesn't play (134 of the Space Quest I remake's 253 sounds do). The name of that channel's
  program comes from the MT-32 bank but not from the MT-32 arrangement: treat it as a guess.
- Only eight preset names were checked against music played on them (Space Quest I's remake). Check
  a surprising one against the MT-32 manual's preset list.
- The skill's unpack reads SCI0 maps only. For SCI1, decode patch 1 with an SCI1 reader first.
