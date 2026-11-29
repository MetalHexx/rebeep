# Space Quest I: a case study

Sierra's Space Quest I: The Sarien Encounter came out in 1986 on its AGI engine, and again in 1991
as a remake on its SCI engine. This page covers how the 1986 version drives the PC speaker, what
ReBeep makes of that, and what the remake offers. It comes from reading the files of the two
copies in eXoDOS as data, without running them on the host, from playing both in the lab, and from
one REBEEPD log of a short session of the 1986 version on the `slow-386sx` VM. Nothing was compared
with a real PC. Start the 1986 version with `SQ`.

## The 1986 version: one voice

Everything in the log is one voice on PIT channel 2:

| When | What the game writes |
|---|---|
| Before its first note | `36h` to `43h`, once: the system timer's control word |
| A note starts | `B6h` to `43h`, the count to `42h`, then bits 0 and 1 of `61h` set together |
| The pitch changes | `B6h` and the new count, with both bits left on |
| A note stops | Both bits of `61h` cleared together |

In many gaps between notes it writes `61h` again with both bits still clear. The notes in the log
run from 99 to 1362 Hz, and most are short: 61 of its 84 stop within two ticks of the BIOS clock,
and the longest lasts 58.

**What ReBeep does.** Each of the 84 notes starts and stops a note on the OPL, and the 39 jumps in
pitch move the note that is sounding. While a note sounds, ReBeep holds bit 1, the speaker bit,
clear. The log has no speaker step, so the speaker itself never moved.

## Telling its parts apart

`B6h` goes out before each count the game loads: 153 times in the log, against 84 notes. GPC's
profile tells screens apart by a control word and the note after it
([its case study](gpc-case-study.md#telling-the-screens-apart)). Here the control word comes with
any note, so it narrows nothing: a rule has to go by the notes themselves. The log doesn't say
which screen or action made which note.

## The 1991 remake

| In the zip | What it means |
|---|---|
| `RESOURCE.CFG`, with `soundDrv = SNDBLAST.DRV` | It comes set to the Sound Blaster |
| `STD.DRV`, which calls itself `IBM PC or Compatible Internal Speaker` | A speaker driver is there. It wasn't tried, so what ReBeep makes of the remake on the speaker isn't known |
| `run.bat` | A menu for DOSBox: it uses DOSBox's `CONFIG` command, and offers sound cards only |
| `SCIDHUV` | The VGA version: start this one on a VM |
| `EGA\`, started with `SCIDUV` | An EGA version of the remake, not tried |

It ran in the lab on its Sound Blaster setting, with ReBeep unloaded.
