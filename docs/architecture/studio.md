# How ReBeep Studio is built

For the curious and for contributors: the modules of `RBSTUDIO.EXE`, ReBeep's configuration program
(its first screen is the patch editor), and the design choices behind them. What a player sees is in
the [studio guide](../guide/studio.md); the hard rules for changing the code are in
[src/studio/AGENTS.md](../../src/studio/AGENTS.md).

## The modules

| Path | Role |
|---|---|
| `main.c` | The entry point, argument handling and the top-level flow (`/?`, `/BENCH`, `/DUMP:`, `/TRACE`, the detection log, splash and menu loop, the splash that loads the library, the Patch Editor flow menu → patch list → synth screen with Esc stepping back, the Game Profiles flow menu → Profiles list (`run_profiles`) and the Profile screen of the one chosen (`run_profile`: its keys, mouse and help, Space and the piano playing the selected sound, saves through `profed_act` and the profiles read again after each; `run_choose`: the patch list over the whole library, from the remembered patch in All, that plays each patch at the sound's pitch as the selection moves and `profed_take`s the one Enter picks; it shares `run_patch_list`, the list loop, with the Patch Editor) with its `ProfLib` and mirror read on entry and freed on leaving, the help, the save prompt and the Save dialog drawn over the synth screen, giving the chip, mouse and ReBeep back at exit) |
| `dos.c` · `dos.h` | Program folder from `argv[0]`; Ctrl+Break, Ctrl+C and critical-error handlers; `dos_hook` and `dos_restore`; file helpers (`dos_read_file` and `dos_read_far`, `dos_make_dir`, `dos_each`, `dos_remove_dir`, the safe save `dos_save_far`, which `dos_save_file` and `dos_copy_file` go through) |
| `patch.c` · `patch.h` | The patch model (`Patch`, `Voice`, `Op`: the editor's values, never registers) and the RBP text file: `patch_parse`, `patch_format`, `patch_read`, `patch_write`; `patch_carriers`, which operators a connection makes heard. The NASM parser in `startup/patch.asm` follows the same rules |
| `dice.c` · `dice.h` | Random and Mutate: a seedable xorshift32 (`dice_seed`, from the BIOS tick count at start), `dice_roll` (a whole voice) and `dice_mutate` (a few small steps); all the tuning is one table at the top |
| `library.c` · `library.h` | The patch library: the `FACTORY` bank in `FACTORY\PATCHES\` beside the program, `USER\` and the other banks in the patches folder; `lib_open` and `lib_load` read it once, `lib_put` keeps it right after a save; lookup (a bare name is `FACTORY`'s), the origin bank (`lib_origin_add`, `lib_origin_drop`: a borrowed first bank, see [the profiles](#the-profiles)), `name_valid`, `path_valid` for `PATCHES=`, `lib_resolve_dir` (the one resolver of `PATCHES=` and `PROFILES=`, as ReBeep's `dir_resolve` does it) |
| `profile.c` · `profile.h` | The game profile model (`Profile`, `Sound`): `prof_parse` reads a `.RBG` as `startup/profile.asm` does (its lines, sections and patch names) plus the studio's `[SOUND]` sections and the `[PROFILE]` line `ORIGIN=`; `prof_load` adds each sound's voice; `prof_format` gives the file back with only the Title changed; `prof_write` saves the changed sounds and the `.RBG`. A `Profile` is a static, its sounds and text far |
| `proflib.c` · `proflib.h` | The profiles list: `plib_open` scans `FACTORY\PROFILES\` beside the program and the profiles folder (`PROFILES=`) and checks each profile; `plib_dir`, `plib_find`; `plib_mirror` (a `Library` of the profiles, so the patch list's list maths work on them); `plib_copy` and `plib_remove`, the two halves of a copy, a rename or a move; `prof_folder_valid` |
| `origin.c` · `origin.h` | A copy's factory original: `origin_add` reads the factory profile a name points to (`plib_dir`, then `prof_load`) and puts its sounds first in the patch library as the origin bank |
| `settings.c` · `settings.h` | `RBSTUDIO.CFG`, read only (`cfg_load`, `cfg_get`): `PATCHES=` and `PROFILES=` |
| `log.c` · `log.h` | `RBSTUDIO.LOG`, replaced each run, each line committed at once (DOS `68h`) |
| `undo.c` · `undo.h` | Whole-`Patch` snapshots in far memory, 100 steps, redo, key-coalesced edits |
| `../factory/patches/*.RBP` | The four factory patches; `targets.json` `files` ships them to `REBEEP\FACTORY\PATCHES\` |
| `opl.c` · `opl.h` | The OPL driver: detection, `opl_regs2`/`opl_regs4` (the one parameter-to-register mapping), live notes on every channel (`opl_note_on`, and `opl_count_on` for a timer count, at the pitch ReBeep plays it), `opl_sink` for tests, `/TRACE` write logging |
| `jingle.c` · `jingle.h` | The splash jingle on `FACTORY\BELL`, advanced by `jingle_poll` from the BIOS tick count |
| `preview.c` · `preview.h` | The patch preview: `preview_start` plays a patch for about a second, at middle C or a timer count (4-OP on an OPL3 when it has one), `preview_poll` keys it off from the BIOS tick count the caller passes, `preview_stop` keys it off at once. The patch list plays each patch as the selection moves |
| `rebeep.c` · `rebeep.h` | The resident ReBeep through AMIS (INT 2Dh): traps off (13h) at start, on (12h) at exit |
| `video.c` · `video.h` | The 80x25 back buffer, the flush to `B800:0000` (or, converted, to a mono card's `B000:0000`), mono detection, blink and cursor handling, the soft font's partial blocks; the `scr_*` screen layer (CP437 text, `SCR_KEEP` colours, boxes, the splash ramp, `scr_dump`); each call clips once and writes its run straight into the buffer |
| `roles.c` · `roles.h` | The one role table (a colour and a mono index per role) and the colour or mono view |
| `ansi.c` · `ansi.h` | `ansi_draw` for the `.ans` art, and `scr_remap_mono` (the shared mono remap) |
| `mouse.c` · `mouse.h` | INT 33h, used only when a driver answers; cells are pixels / 8 |
| `keys.c` · `keys.h` | The one table of key bindings (`id, ctx, scan, mods`), `key_lookup`, the piano's scan codes (`key_piano`) and the name row's characters (`key_name_char`) and the Title's (`key_text_char`); `HELP_ROWS[]`, the one place help page 1's text lives, `HELP_SOUND[]`, its right column on a profile's sound, and the one-page tables of the Profiles list and the Profile screen (`HELP_PROFILES[]`, `HELP_PROFILE[]`) |
| `kbd.c` · `kbd.h` | The `INT 09h` handler: make and break codes, a key-state table, an event queue. E0-prefixed keys arrive as `KBD_EXT` codes, the fake shifts around Print Screen are dropped, Pause's `E1 1D 45 E1 9D C5` is swallowed, and a key's make repeats while it is held. It calls the old handler (the BIOS keeps the shift state, lock lights and Ctrl+Alt+Del), then empties the BIOS buffer, so DOS never sees a key and can't pause on Ctrl+S. `kbd_wait` halts the CPU (`STI` then `HLT`, after the queue is found empty with interrupts off) until the next interrupt, and every waiting loop in `main.c` calls it once a pass: without it a loop spins flat out, and an emulator such as 86Box on a slow CPU model runs below real time and its audio runs dry. Under Jemm the `HLT` is emulated in ring 0 |
| `editor.c` · `editor.h` | The editor's logic, no drawing: rows and values (`editor_change`, `editor_bar`), the 4-OP variant, the name, the piano and its releases, undo, a key event or a click to an action (`editor_event`, `editor_press`), Random and Mutate (`editor_dice`), the Save dialog and its lines, the leave and its save prompt (`editor_leave`, `editor_act`), and the profile mode on one of a profile's sounds (`editor_open_sound`) |
| `profed.c` · `profed.h` | The Profile screen's logic, no drawing: `ProfEd` holds everything the screen draws (focus, Folder, Name and Title, the marks and their count, a prompt's lines and focused button, the refusal's reason); a key event or a click to an action (`profed_event`, `profed_press`), moving and typing (never the piano), Folder's choices (`FACTORY` ahead of `USER` while only Folder differs from ReBeep's own file), taking a patch into a sound (`profed_take`, which marks the sound only when the voice differs from its file) and the profile's factory original (`profed_origin`), and `profed_act`, which saves by the rules (in place, copy, move, ReBeep's own as a copy, the replace warning, the refusals), leaves with unsaved changes, answers the prompts, and gates Ctrl+E (`PA_EDIT`: the two prompts before the patch editor, `ProfEd.edit`, `profed_sound_path` and `profed_set_sound` for the editor's hand-over) |
| `scr_log.c` · `scr_spl.c` · `scr_menu.c` · `screens.h` | The detection log, the splash, the menu and the "coming soon" page of Settings |
| `scr_help.c` | The pop-up frame (`dim_under`, `window_draw`) the two-page help (`help_draw`, with the profile's SOUND column on page 1 when the editor is on a sound; `help_hit`, `help_detected`) and a one-page help from a help-row table (`help_rows_draw`) |
| `scr_save.c` | The save prompt (`save_draw`, `save_hit`), the Profile screen's prompts in the same window look and button layout (`prompt_draw`, `prompt_hit`: title, say lines, buttons, an unfocused button lighting its first letter only when typing it picks it; a say line that would reach the frame, with names at their limit, widens the window on both sides) and the Save dialog (`dialog_draw`, `dialog_hit`) |
| `scr_prof.c` | The Profile screen: `profile_draw` from a `ProfEd` alone (the path bar, To load and the unsaved count or the refusal, Folder, Name and Title, the sounds with their marks, the legend, the key bar, then the open prompt), `profile_help` (its `HELP_PROFILE` page) and `profile_hit`, which fills a `ProfHit` for a click |
| `scr_list.c` | The patch list: `list_draw` from the library for a view (All, or one bank), `list_scroll` (the window that keeps the selection and its bank heading in view), `list_item_at` (a click's row to an entry), the view switcher and paging. Its `ListLook` (the path bar, a row-1 heading and the key bar's `Take`/`Back`) makes the list that chooses a sound's patch; a bank's heading and switcher name come from `lib_bank_label`, and the origin bank's rows add the sound's name at column 36. Its body walk (`list_body`, a row callback per entry), switcher (`list_switcher`, the count text passed in) and note (`list_note`) are shared with the Profiles list |
| `scr_plst.c` | The Profiles list: `plist_draw` over a `ProfLib` and its mirror (the path bar, Name and Title columns, the `/G:` legend, the key line, rows through `list_body`) and `plist_help`, its `HELP_PROFILES` page |
| `scr_syn.c` | The synth screen, a port of the mockup's `synth()` for both variants, drawn in parts (`synth_draw`, `synth_redraw`; `synth_parts` says which parts differ between two Editors), and `synth_hit`, what a cell is for a click (it shares the toolbar columns `TB_*` and the grid constants with the drawing) |
| `sample.c` | The fixed sample data (the fixed sample version, the sample detection, the sample patch list, patch 2 of 9 BRASS, the sample Profiles list (four profiles in three folders), the Profile screen's states built in a static `ProfEd` with no disk, the editor on a profile's sound (static `Editor` and `ProfEd`), the help's Detected line and log path) and the screen names `/DUMP:` can draw |
| `data/SPLASH.ANS` · `data/MENU.ANS` | The art; `targets.json` `files` ships them to `REBEEP\` |

## The library

- **Read once per run.** `lib_open` settles the folders and counts the `.RBP` files without reading any: the checks screen
  shows the count in an instant. `lib_load` reads them on the splash behind a `Loading patches` percentage, into one far
  block sized to the files (20 bytes an entry, about 24 KB for 1,151 patches). It holds at most 2,048 patches and, besides
  `FACTORY` and `USER`, 64 banks; the rest are logged and left out. Entering the Patch Editor reads nothing.
- **Order is the index.** `FACTORY`, `USER`, then banks by name, names sorted within each, so a bank's entries are
  contiguous: `lib_bank` and the patch list find a bank's ends by halving, and a row or a click is a sum over the banks, not
  a scan of the patches.
- **A save updates one entry.** `lib_put` lists the saved patch in its place (starting a bank in its sorted place when it is
  new). Nothing rescans the folders.

## The profiles

- **The file.** A game profile is a folder `NAME` holding `NAME.RBG` and the `.RBP` patches it plays. `prof_parse` reads the
  lines as ReBeep does (`[NAME]` headers, `KEY=VALUE` trimmed, `;` comments, CRLF or LF, keys in any case) and takes only what
  the studio needs: the Title (`[PROFILE]` `NAME=`, 1 to 24 characters), the patches played (`DEFAULT=` and every rule's and
  effect's `PATCH=`, upper case, once each, first seen first, at most 8) and its own `[SOUND]` sections, which ReBeep skips as an
  unknown section: `PATCH=` (a patch the profile plays, once), `NAME=` (1 to 14), `DESCRIPTION=` (up to 53) and `PITCH=`, a
  timer count read as ReBeep's `get_word` does (decimal, or hex with a trailing `H`, 1 to 65535). A refusal returns the reason,
  with its line number when one line is to blame. A file over 4,096 bytes is refused.
- **Screen order.** The `[SOUND]`s in file order, then each played patch without one, in the order played, under its file name:
  a profile written before `[SOUND]` existed still opens.
- **A copy remembers its original.** A profile's `[PROFILE]` may say `ORIGIN=NAME`, the factory profile it started from.
  The studio never writes it: it is in each factory `.RBG`, and a copy keeps it because `plib_copy` copies the file and
  `prof_format` changes only the Title's bytes. `prof_parse` reads it into `Profile.origin` (upper case; the first value that
  passes `name_valid`, else none; never a refusal). The open profile's origin is `from_name` for ReBeep's own, else
  `pr.origin` (`profed_origin`), never the fields as typed. A copy made before the line existed has none.
- **The origin bank.** In the list that chooses a sound's patch, `origin_add` puts the original's sounds at the head of the
  patch library for as long as the list is open (`lib_origin_add`: entries moved up, `Library.origin` far block holding the
  heading `GPC (FACTORY)`, the profile's folder and each sound's name). Its entries have a folder no real one can have
  (`*ORIGIN*`), so `lib_same_bank` and the list maths see a bank; `lib_path` reads its files from the profile's folder, not
  the patches folder. `lib_origin_drop` takes it away and the library is as it was. With no origin, a profile that does not
  read (logged) or no room or memory, the list opens without it.
- **Only the Title changes.** `prof_format` copies the text byte for byte and swaps the value of `[PROFILE]`'s `NAME=` (a
  new line right after the header when there is none); `prof_write` saves the changed sounds, then the `.RBG`, each through
  `dos_save_far`. The 4,096-byte limit is checked before anything is written.
- **Far data.** A `Profile` is about 70 bytes near; its eight sounds (voices included) and its two file buffers are `_fmalloc`ed
  by `prof_init`, and a patch passes through one static near `Patch` to reach `patch_read` and `patch_write`. `Profile` and
  `ProfLib` are statics, never locals.
- **The list.** ReBeep's own profiles are the folders of `FACTORY\PROFILES\` that hold `NAME.RBG`; the player's are
  `<profiles folder>\FOLDER\NAME\NAME.RBG`, one level of folders (`PROFILES=`, else `PROFILES` beside the program). `plib_open`
  lists `FACTORY`, `USER`, then the other folders by name, names sorted in each, up to 256 profiles and 64 folders. Each is
  checked with the whole of `prof_parse` and a look for each patch file; one the studio would refuse is logged with its reason
  and left out, as is a `FACTORY` folder in the profiles folder and a folder or profile with a bad name.
- **Copy, rename, move.** `plib_copy` makes `FOLDER\NAME` and copies each file of the source into it with `dos_copy_file`, the
  `.RBG` under the new name (the safe save's own `.$$$` and `.BAK` files are left behind). Onto a profile that is there it
  then deletes the target's other files, so the target holds exactly the copy. A failure removes what the copy made and leaves
  the source alone. A move is `plib_copy`, `prof_write` into the new folder, then `plib_remove` of the old (its `.RBG` first,
  then the rest, then the folder; the parent folder stays). `FACTORY` is only read: never a destination, never removed.

## The editor and its saves

- **The editor draws nothing and owns the history.** `editor.c` holds the one `Undo`; `editor_open` clears it, silences every
  note and programs the voice. A change records its undo step after the fact (`undo_edit(before)`) only when the patch
  differs, with the key (row, operator) and `repeat` for a typematic repeat or a drag, and marks it `dirty`. The editor
  also keeps the patch as opened or last saved: undo and redo clear `dirty` when they arrive at those values and that name
  (a change by hand back to them does not). Modifier state comes from the event stream (`Editor.mods`), not from
  `kbd_down`, so a Ctrl released before its key is read still counts. The piano plays from make codes: a key already lit is
  ignored (typematic). Every note is released on a patch switch, on a pop-up (`editor_release`) and at exit, so a missed
  break code never hangs a note.
- **One octave.** The patch's own octave is the only one: the piano's keys follow it (the Z row from C3 at octave 4) and
  Ctrl+Up and Ctrl+Down step it as an edit, like the octave row. Held notes are named from it.
- **Random and Mutate are one ordinary edit.** `editor_dice` rolls or nudges the variant shown, between two `undo_break`s,
  and commits it like any change. A roll starts every carrier loud and ends it after the release (floors on its Attack Rate,
  Output Level and Release Rate; a fast decay can still make a short pluck), rarely picks high feedback, and takes waveforms
  only up to the chip's limit; a mutation never changes the connection and never lowers a carrier past a floor. Held notes are
  not released: they take the new voice. The press then plays the last piano key (C4 until one is played) until F12 and F11
  are both up (`Editor.diceKeys`); a key the piano already holds is re-keyed and stays the piano's. A typematic repeat is
  dropped before the message clears. Never Ctrl+F12: 86Box sends Ctrl+Alt+Del to the guest on it, and DOSBox changes its
  speed on Ctrl+F11 and Ctrl+F12.
- **The open patch remembers its file.** `Editor.folder` and `file` say where it came from, so the Save dialog can say
  `Updates:` and the list can follow it.
- **The Save dialog is the one way to save.** Ctrl+S, and the prompt's Save, open it on the patch's name and bank (a `FACTORY`
  patch starts on `USER`). `dialog_plan` is the one place that decides: it fills the lines the dialog shows (`New patch`,
  `New bank`, `Updates`, `Replaces`, `To load`) and, only when Enter is pressed and the lines allow it, writes, so
  the dialog says what the save does. `To load` is always `REBEEP /P:BANK\NAME`, `USER` included. A save never deletes a file. The rules, first match wins:
  - a bad name, or a bad, taken or reserved new-bank name, refuses (`FACTORY` and `USER` are reserved);
  - a full list (2,048) refuses a patch that is not already listed;
  - else it writes `BANK\<NAME>.RBP` in any bank but `FACTORY`, which `lib_bank_path` refuses. A new bank's folder is made
    first (`dos_make_dir`). A file already there is replaced, and the line says so with a `!`.

  A refusal leaves the dialog open and Enter does nothing. A write goes through `dos_save_file`, then `lib_put`, and the
  open patch becomes the saved one, which starts a new undo step so undo can get back to it. A failed write keeps the old
  file, closes the dialog, and `dos_write_why` picks the message (`Disk full`, `Read-only disk`, `Can't write <path>`).
- **The save prompt guards a leave.** `editor_leave` on a dirty patch opens it (`Editor.prompt`, `pend`) instead of leaving.
  Save opens the dialog for the same leave; the leave goes on only after a successful save or a Discard. Esc, Cancel, a click
  outside and a failed write drop it. The help, the prompt and the dialog take every key while open (`K_HELP`, `K_PROMPT`,
  `K_SAVE`), so every `K_SYNTH` and `K_GLOBAL` binding has a help row (`T_SAVE` checks).
- **The message area is wider when no note is held:** from column 33 (38 cells) instead of 45 (26 cells), because the save
  messages do not fit 26.
- **Profile mode edits one of a profile's sounds.** `editor_open_sound` sets `Editor.prof` (the `ProfEd`), `snd`, and the
  top row's own copies, `spec` (`USER\GPC2`) and `sound_name`: `Editor.folder` is too short for a spec, and `synth_parts`
  compares a copy of the `Editor` with the `Editor`, so a field read through the shared `prof` would never differ.
  `bpos` and `btotal` are the sound's place among the profile's. The baseline (`saved`) is the sound's voice as
  `<dir>\<PATCH>.RBP` holds it, read when the sound opens; one that arrives changed from the Profile screen opens dirty with
  its change in place as the first undo step, so undo back to the baseline clears `dirty`. There is no Save dialog, no bank and
  no library (`editor_act`'s `lib` is not used): PgUp, PgDn and the top row's arrows step through the sounds, wrapping, and
  Ctrl+PgUp and Ctrl+PgDn do nothing.
  - **Saves.** Ctrl+S (`EA_SAVE`) and the prompt's Save write only that sound's file, `patch_write` into the profile's own
    folder (`profed_sound_path`: `plib_dir` of `from_folder` and `from_name`, never a bank, never `FACTORY`: the gate
    guarantees a factory profile is copied first), then hand the voice to the profile, clean, and say `Saved Engine`. A failed
    write keeps the file, says why and leaves the sound dirty, dropping the leave the prompt guarded. Discard reads the file
    again and the profile's copy becomes the file's.
  - **Leaving.** Every way out (`go_sound`) first hands the sound back as it stands, so the Profile screen shows each sound as
    the editor left it, and the profile's focus is on it. Esc returns to the Profile screen, asking first when dirty.
  - **The gate.** `profed_act` on Ctrl+E (`PA_EDIT`) opens the editor at once when the player's profile has nothing unsaved but
    that sound (its change goes in with it). Otherwise it sets `ProfEd.edit` (the sound plus 1) and opens `PP_FIRSTCOPY` for
    ReBeep's profile (Save applies the first-change rule, so the copy goes to `USER`, never `FACTORY`) or `PP_FIRSTSAVE` for
    another unsaved change; Save runs the one save flow (Copy or move, the replace warning), and a save that succeeds is
    `PA_SAVED` with `edit` still set. `run_profile` reads the profiles again and only then opens the editor
    (`editor_init` before, `editor_done` after). Cancel, a refusal and a failed write clear `edit`. `run_synth` skips
    `remember_patch` in profile mode.

## The screens

- **Two mono rules.** Screens that came from the HTML mockup (synth, help, save prompt, Save dialog) take the role table's mono
  column. Screens that came from an `.ans` (splash, menu, detection log, patch list) draw standard-view indexes, and in mono
  every cell passes through `scr_remap_mono()` last, cells drawn on top of the art included (it moves only index 2, to 12).
- **Art colour order.** `ansi_draw` reads standard ANSI SGR (31 red, 34 blue, 33 yellow, 36 cyan). The project's art was
  packed in PC order (`30 + index`), so a new `.ans` drop is converted on the way in: inside `ESC[...m` only, swap 31/34,
  33/36, 41/44 and 43/46, every other byte (the SAUCE record too) unchanged. The converted file opens correctly in an ANSI
  editor and renders to the indexes the references hold.
- **One grid for both variants.** The 2-OP synth screen is the 4-OP one with wider slots (`cell()`'s `z`): the
  parameter-name column and operator 1's left edge sit at the same cells, the bars end one cell before each slot's rule.
  Never lay 2-OP out apart.
- **The envelope is integer maths.** `env_levels` in `scr_syn.c` is the mockup's envelope as whole numbers over a common
  denominator (no floating point, and no product past 32 bits: `round_scaled` divides by shift and subtract). The waveform
  is a table of 20 heights per shape. Both match the mockup.
- **A monochrome display** is BIOS mode 2 or 7 at start, or a mono analog monitor the VGA BIOS reports (`INT 10h
  AX=1A00h`, code 07h or 0Bh). It selects the mono view, as `/VIEW:MONO` does on any display.
- **A mono card** (mode 7: MDA, Hercules, or an EGA or VGA set up for a mono monitor) is drawn at `B000:0000` and shows
  no colours. The screens draw in colour as ever, and `video_flush` converts each cell: text on a background that is
  neither black nor dark gray is inverted; other text is bright for colours 9 to 15 and normal for the rest; spaces,
  blocks and shades become the blocks that cover their parts that aren't black; nothing gets attribute 00h, on which the
  mouse cursor can't be seen. Where two things differ by colour alone, the drawing asks `scr_mono_card()`: a held piano
  key is a bullet, a modulator's pill is plain, and `dim_under` blanks the blocks it dims. Dim text looks normal.
- **The soft font.** On an EGA or VGA that drives the screen with a 14 or 16 line cell, `video_init` loads fifteen partial
  blocks (1 to 15 scanlines tall) with `INT 10h AX=1100h` over line-drawing codes no screen uses, so the envelope band
  draws heights of `4 * lines - 1` (63 on a VGA, 55 on an EGA) instead of half blocks. The reserved codes are
  `C7 CA CB CC CE CF D0` to `D8` (`VIDEO_BLOCK`): a screen must not draw them. `video_restore` puts the ROM font of that
  height back (`AX=1104h` or `1101h`; on a mono card it sets mode 7 again) at exit, which replaces a code-page font
  `DISPLAY.SYS` had loaded.
- **Blink and the cursor come after the font.** On IBM's EGA a font load reprograms every video register from the mode
  table, turning blink back on and showing the cursor, so `video_init` turns both off only after the load. DOSBox-X does
  not do this: look at an EGA VM after a change here.
- **The read-back.** The BIOS answering is not the font holding the blocks, so after the load `video_init` reads the fifteen
  glyphs back from the font in plane 2 (`A000:0000`, 32 bytes a code) and compares them with what it wrote. An EGA's
  sequencer and graphics controller are write-only, so the read sets the registers it needs, with interrupts off, and puts
  back the values the BIOS programs for text mode 3 (or mode 7). It does not check that block 0 is the font on show. `T_FONT` runs under
  each DOSBox-X machine and pins 0 lines on a `cga`, 14 on an `ega` and 16 on a `vgaonly`, and that a ROM font put back
  reads as missing (`video_blocks_in_font`).
- **The fallback.** Any other card or cell height (CGA, MDA, Hercules, an 8-line mode) keeps the half blocks with a lit rim, and so does a card where the read-back fails.
  `video_set_block_lines` chooses the path whatever the card.
- **The dump rule.** `/DUMP` draws the 16-line path on every card, so one set of reference screens holds for all of them;
  the half-block path is checked by `T_ENV`, not by a reference screen.
- **Dump mode** (`/DUMP:<screen> [/VIEW:MONO] /O:<file>`) touches only the art and the output, plays nothing, shows no
  mouse and uses `sample.c`'s data. An unknown screen exits 4 and writes nothing. Drawable: `detectlog`, `splash`,
  `splash-load`, `menu`, `patchlist`, `patchlist-bank`, `synth-4op`, `synth-2op`, `help1-4op`, `help2-4op`, `help1-2op`,
  `help2-2op`, `save-4op`, `save-2op`, `savedlg-4op`, `profiles`, `help-profiles`, `profile`, `profile-changed`, `profile-own`, `profile-replace`, `profile-copymove`, `profile-leave`, `profile-choose`, `profile-firstcopy`, `profile-firstsave`, `help-profile`, `synth-profile`, `help1-profile` (a reference screen the program cannot draw fails the studio suite).
- **The Profiles list** looks and moves like the patch list: the same views (All with a heading rule per folder, or one folder), keys and mouse (a click selects, a double click opens, the arrows in the top border switch views), over `plib_mirror`'s `Library` of the `ProfLib`, so `list_move`, `list_scroll` and the rest are the patch list's own. The list is read when Game Profiles opens and freed when it goes back to the menu; after a save the profiles are read again and the mirror rebuilt at once. Enter opens the profile with `profed_open`; a profile that will not open is logged and its reason shown under the list, which stays. Redraws only on a change.
- **The Profile screen** is drawn from `ProfEd` alone, so `sample.c` builds each state with no disk. It uses the lists' colour indexes (mono through the shared remap); its prompts and help are role-drawn over it, the prompts dimming rows 1 to 23 first. The path bar shows the profile as it is on disk (`GPC`, `USER\GPC2`), and the focused field is lit with a cursor while it takes text and no prompt is open. Space plays the selected sound at its game pitch (`preview_start` with its `PITCH=`; once per press, a held Space's typematic repeats are ignored through `last_make`) and the piano rows play its voice from `KB_LOW`, but never while a field has the focus (typing wins); moving the selection or opening anything stops the preview, and `preview_stop()` comes before each `opl_set_voice`. A click picks a field, a Folder arrow, a sound or a prompt button; a click outside a prompt cancels it; a double click on a sound is Enter. Saving and leaving go through `profed_act`, and the `ProfLib` and its mirror are read again at once after a save. Redraws only after a key or a click. Ctrl+E opens the patch editor on the selected sound once the gate is passed ([the editor's profile mode](#the-editor-and-its-saves)); the Profile screen then shows the sound as the editor left it. The two gate prompts (`Save your copy first`, `Unsaved changes` with Save and Cancel) have a window of their own, grown on both sides when a line would leave no cell before the frame.
- **The patch list** plays the piano from `KB_LOW` on the selected patch (`piano_down` and `piano_up` in `main.c`, shared with the Profile screen): a held key sounds until it comes up and its typematic repeats are ignored, and moving the selection, Enter or Esc lets every held note go. The keys are free there because `K_MENU` binds no letters or digits. It shows a view: All, or one bank, and it comes back on the view you left. Paging moves a screenful in All
  and 12 entries in a bank. Moving the selection plays the patch at middle C (`preview.c`): the list redraws first, then the file
  is read and played, and any move, Enter or Esc keys it off.

## The OPL while the studio runs

Every register write goes through `opl_write` (the ports, or `opl_sink`, and `log_trace` under `/TRACE`) with the
status-read delays per chip that `opl.asm` uses. Switching between two- and four-operator voices keys every channel off
before `104h` changes. A four-operator voice does not play on an OPL2. `opl_shutdown` leaves `104h` and `105h` at 0; call
`rebeep_resume` after it so a resident ReBeep re-initialises.
