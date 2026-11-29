# studio tests

> C test programs for `RBSTUDIO.EXE`'s modules, compiled with Open Watcom and run headless in DOSBox-X.

## What's here

| Path | Role |
|---|---|
| `T_*.C` | One test program each (8.3 name), compiled with `testlib.c` and every `src/studio/*.c` except `main.c`. Not listed: `T_SMOKE` (the build's smoke test), `T_UNDO`, `T_AMIS` (`rebeep.c` against a fake resident ReBeep), `T_KBD` (the keyboard hook leaves the BIOS buffer empty) and `T_OPLKND` (proves the OPL2 rerun) |
| `testlib.h` · `testlib.c` | The C mirror of `interpreter/testlib.inc`: `t_case`, `t_check`, `t_checkl`, `t_done` |
| `T_PFILE.C` · `T_PRFILE.C` | The patch file: the staged factory files, round trips and every accepted or refused shape (the case list P05's `T_PATCH` shares). The game profile: the staged factory GPC with its six sounds, every `[SOUND]` limit and refusal (14 and 15 characters, 53 and 54, a pitch of 0, 65535, 65536 and bad hex), the 8-patch and 4,096-byte limits, the screen order, the byte-for-byte round trip in CRLF and LF, the Title rewrite with and without a `NAME=` line, `[PROFILE]` `ORIGIN=` (read, ignored when invalid, first valid wins, kept by a save), `prof_write` saving only changed sounds |
| `T_PLIST.C` · `T_PRLIB.C` | The library: a tree built on C: at run time; open, load and progress, order, banks, lookup (a bare name is FACTORY's), 4-OP marks, `lib_put`, the 2,048 limit, name and path rules. The profiles list, the same way: the scan order and what it logs and leaves out, `plib_dir`, `PROFILES=`, the 256 and 64 limits, `plib_copy` and `plib_remove` as a copy, a rename, a move and a replace, a failed copy that leaves the original, the reserved and DOS device names refused, `plib_mirror` over a three-folder list giving the views and moves the patch list's maths expect; the origin bank: its entries, paths, absence and clean removal, `patch_lib` as it was |
| `T_PRED.C` | The Profile screen's logic over a tree built at run time (a factory-like profile and the player's own): moving and typing on Folder, Name and Title with the piano kept quiet, Folder's choices, `profed_take` (marked only when the voice differs from its file) and `profed_origin`, `ORIGIN=` kept by a copy and a copy of a copy, the marks and count, every save (in place, copy, move, ReBeep's own as a copy, the replace warning in both flows, a new folder and the list read again), each refusal, a failed write that keeps the old files, leaving with Save, Discard and Cancel, the prompts' lines and keys (names at their 8-character limit said whole and drawn inside the window's frame), a held Space playing once, the Ctrl+E gate (ReBeep's profile asks for the copy first, the player's asks to save another sound or a field first, its own change is carried in, and a Cancel, refusal or failed save drops the edit while the copy leaves the re-read list holding it), and every Profiles and Profile binding documented by its help table; the factory files are checked byte for byte |
| `T_CFG.C` | `RBSTUDIO.CFG` reading, `PATCHES=` resolution, the log, and a safe save that fails on a read-only scratch file |
| `T_VOICE.C` | The OPL driver through `opl_sink`: the factory records, the 4-OP slots and bits, KSL and OL edges, octave shift, notes at a timer count, slot stealing, the patch preview, shutdown, tracing; detection on the real chip |
| `T_LSCRL.C` | The patch list over a synthetic library: the scroll window, row hit-test and moves in All and in a bank view, the view switcher and the view a return keeps, an 8-character name drawn whole, the choosing list's look, the origin bank's heading, rows and arrows |
| `T_PRSCR.C` | The Profile screen's `profile_hit`: the fields, Folder's arrows, a sound's row across its width, and with each prompt open its buttons, the rest of its window and the outside |
| `T_SAVE.C` | The Save dialog over a tree built at run time: each line it can show and what Enter does, the starting bank and bank steps, a new bank's folder, the refusals, the mouse, a failed write that keeps the old file, a USER patch equal to its factory one just saving, the save prompt guarding a leave, the help's keys, and every non-piano binding documented by a help row (on a profile's sound too: its SOUND column has no bank row) |
| `T_EDIT.C` | The editor without drawing: value ranges and wrap, the Waveform limit by chip, the 4-OP variant from FM and AM, undo coalescing, the octave, Random and Mutate with their held note, the piano and its releases, key events through the table, a bar's mouse values, PgUp/PgDn and Ctrl+PgUp/PgDn across banks; on a profile's sound (over a profile built at run time): the top row's fields, a sound that arrives changed and undo back to its file, Ctrl+S writing only that sound's file (and nothing in FACTORY), a failed write, PgUp/PgDn with Save, Discard and Cancel, Esc back with the sound selected, and the bank keys and arrows doing nothing |
| `T_DICE.C` | The dice: rolls stay in every range and the Waveform limit and give each carrier its floors, a seed repeats; a nudge keeps the connection, moves one to four values a small step and never takes a carrier below its floors |
| `T_REDRW.C` | The synth screen in parts: `synth_parts` and `synth_redraw` over the old screen against a fresh `synth_draw`, for each field the drawing reads, in both variants and views, and the Save dialog; the top row's profile fields (`SD_TOP`); the primitives' clipping and `SCR_KEEP` |
| `T_ENV.C` | The envelope band in sixteenth blocks: the pinned heights at 16 and 14 lines, the cells that carry them, the half-block fallback. `T_FONT.C` is the font read-back under `cga`, `ega` and `vgaonly` (a first line `/* SUITE: MACHINES */`: one run each, the machine's name as the argument) |

## Rules

- `rebeep test run --suite studio` compiles each `T_*.C` into its own `build/studio-tests/<NAME>/` with the same `compileExe`
  wrapper and flags as `build run`, with `tests/studio` on the include path, then runs them in DOSBox-X, up to 4 at once
  (`--jobs`). The results use the `RESULT.TXT` protocol in [../AGENTS.md](../AGENTS.md); a program returns `t_done()` from `main`.
- **Studio headers are included by path** (`"../../src/studio/video.h"`): `src/studio` is not on the include path, its `dos.h` would shadow `<dos.h>`.
- `t_case("name")` opens a case and closes the previous one; `t_check(ok, "what")` and `t_checkl(got, want, "what")` record the case's first failure (`FAIL <case>: <what>: got N, want M`); `t_done()` prints `DONE <n>`.
- A first line of `/* SUITE: OPL2 */` runs the program a second time as an OPL2 card with the argument `/OPL2` (the first run
  is DOSBox-X's default OPL3); `T_OPLKND.C` fails if the suite's `-set "sblaster oplmode=opl2"` stops taking effect.
- The factory files, patches and profiles, are staged under `FACTORY\` beside the program, so a test reads the real ones.
- **Reference screens** are `tests/screens/<screen>.<view>.scr`, view `vga` or `mono`: one per screen, state and view, among
  them `splash-load`, `patchlist-bank` and `savedlg-4op`. The format (UTF-8, LF): line 1 `# ReBeep reference screen: <screen>, <view>`,
  line 2 `# <sample state>`, `glyphs` and 25 rows of 80 characters (a CP437 byte as the character the VGA font draws, byte 0 a
  space), `fg` and 25 rows of 80 upper-case hex digits, `bg` and 25 more (8-F are the iCE bright backgrounds). Two cells match
  when the glyph and background are the same, and the foreground too unless the glyph is a space. The files are byte-for-byte
  copies of the project's exports, which stay outside the repo, so a screen change edits its `.scr` first (see
  [src/studio/AGENTS.md](../../src/studio/AGENTS.md)). **The one version exception:** the reference screens and `SAMPLE_VERSION`
  in `sample.c` hold a fixed sample version, so a bump never changes them (`version check` skips only those).
- **The screen check**, reported last, compiles `RBSTUDIO.EXE` once, into `build/studio-tests/screens/`. A folder there per
  machine, `<machine>/`, gets a copy, the factory files, the data files deployed under `REBEEP` and one `DUMPS.BAT` (`RBSTUDIO /DUMP:<screen> [/VIEW:MONO] /O:Dnn.DMP` per
  reference), run in one DOSBox-X start; each 4000-byte dump is compared (`tools/lib/screens.mjs`) with its `.scr`, failing with
  the first differing cells. A screen RBSTUDIO cannot draw exits 4 and fails the run. The set runs under the default machine and again under DOSBox-X's `machine=cga`, `ega` and `vgaonly` (reported as `SCREENS (cga)` and so on): the blink-off path differs on a CGA, so the attributes must still match. A dump cannot show whether blink is really off, so also look at a bright-background screen (the synth focus bar, the save prompt's buttons) in DOSBox-X under `machine=cga` and `ega`.

## Pitfalls

- Keep C89 and the studio's medium model; a program has the same 64 KB data group and 2 KB default stack as `RBSTUDIO`, and fails unless it prints `DONE` last and writes `RESULT.TXT` within DOSBox-X's 60 s.

## Run / test

```sh
rebeep tool fetch open-watcom
rebeep test run --suite studio
```

## Related

- [../AGENTS.md](../AGENTS.md) · [src/studio/AGENTS.md](../../src/studio/AGENTS.md)
