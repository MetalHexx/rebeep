# Changelog

Player-facing changes to ReBeep, in [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) format.

## [Unreleased]

## [0.4.0] - 2026-11-28

### Added

- **Game Profiles in ReBeep Studio:** open a profile from the main menu to hear its sounds, choose
  their patches, edit them, and save a copy of your own
  ([game profiles](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/game-profiles.md#the-profile-screen)).
- **The Profile screen plays as you move:** each sound plays as the screen opens and as you move to
  it, and ReBeep's own profile can be set back to `FACTORY` until something changes
  ([game profiles](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/game-profiles.md#the-profile-screen)).
- **The patch list plays as you move:** each patch sounds as you move to it, and the piano keys play
  the selected patch while you hold them
  ([studio](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/studio.md#the-screens)).
- **A copy remembers the profile it came from:** choosing a patch for one of its sounds also lists
  that profile's own sounds, first, so you can put one back as it shipped without discarding the rest
  of your edit ([game profiles](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/game-profiles.md#choose-a-patch)).
- **`[SOUND]` in profiles:** a profile can name each of its sounds and say when it plays, which
  the studio shows ([profiles](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/profiles.md#sound)).

### Changed

- **A bare `/P:` or `/G:` name always means ReBeep's own,** and `FOLDER\NAME` is yours. A patch
  of yours loaded by a bare name now needs `USER\`, as in `/P:USER\MYLEAD`
  ([playing](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/playing.md#pick-a-voice)).
- **Profiles live in `PROFILES\FOLDER\NAME`,** loaded with `/G:FOLDER\NAME`
  ([profiles](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/profiles.md#the-folder)).
- **A profile file can be up to 4,096 bytes,** room for the names and descriptions of a profile's sounds
  ([profiles](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/profiles.md#limits)).

### Fixed

- **ReBeep Studio's menus** no longer keep the CPU busy while they wait for a key, which could slow
  86Box below full speed ([studio](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/studio.md#the-screens)).

### Removed

- **Reset to factory (Ctrl+R)** is gone from the patch editor: a patch of yours no longer stands in
  for a factory one, so there is nothing to reset ([studio](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/studio.md#the-keys)).
- **The Save dialog's override lines** are gone: saving a patch named like a factory one just makes
  your own patch, loaded as `/P:USER\NAME` ([studio](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/studio.md#saving)).

## [0.3.0] - 2026-11-27

### Added

- **Game profiles:** `REBEEP /G:name` gives each part of a game its own patch, such as one for the
  title music and another for the menus. A profile is a text file for now: a profile editor, the
  Game Profiles screen in ReBeep Studio, is coming next
  ([playing](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/playing.md#game-profiles)).
- **Sound effects in patches of their own:** a profile can give a game's effects, such as a race's
  start lights or a tire squeal, their own patch, taking turns with the engine or the music as in the game
  ([game profiles](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/profiles.md)).
- **A profile for Grand Prix Circuit** comes with ReBeep: `REBEEP /G:GPC` gives the intro, the menus,
  the engine, the start lights and the tire sounds their own voices
  ([Grand Prix Circuit](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/compatibility.md#grand-prix-circuit)).

### Changed

- **The factory patches moved** to `FACTORY\PATCHES` in ReBeep's folder. `INSTALL` moves them on an
  update, and `/P:` names stay the same ([banks](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/studio.md#banks)).
- **ReBeep takes a little more memory:** 5 KB once loaded, up from 3.6 KB, with or without a profile
  ([how it works](https://github.com/MetalHexx/rebeep/blob/main/docs/architecture/how-it-works.md#game-profiles)).

### Fixed

- **Choppy sound in the studio's menus and lists:** the studio no longer spins while it waits for a key,
  so an emulator such as 86Box holds full speed and patches play cleanly on the menus, the lists and
  the Profile screen.
- **Long lines on a DOS screen:** ReBeep's longer messages, such as why a patch wasn't used, now
  break into lines that fit 80 columns, and so do `RBSTUDIO /?` and the comment at the top of a patch file
  ([troubleshooting](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/troubleshooting.md#a-patch-was-not-used)).

## [0.2.0] - 2026-11-26

### Added

- **ReBeep Studio**, a patch editor that comes in the package: shape your own FM sounds, play them on the keyboard,
  roll random new ones, and collect them in banks you can share
  ([studio](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/studio.md)).
- **Your own sounds in your games:** `/P:` now takes a patch by name, whether you made it or it came with ReBeep
  ([playing](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/playing.md#pick-a-voice)).
- **Four-operator voices:** on an OPL3, a patch can use four operators for a fuller sound
  ([playing](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/playing.md#pick-a-voice)).

### Changed

- **Ctrl+Alt+N** now switches between the faithful voice and the loaded patch
  ([playing](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/playing.md#hotkeys)).

### Removed

- **`/P:1` to `/P:4`:** use `/P:ORGAN`, `/P:FLUTE`, `/P:BRASS` or `/P:BELL`. Update old boot and batch files too, or
  ReBeep reports a bad option and doesn't load
  ([playing](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/playing.md#pick-a-voice)).

### Known issues

- **OPL2 cards** such as an AdLib: the faithful voice hasn't been checked by ear. If it sounds wrong, pick a patch,
  such as `REBEEP /P:ORGAN` ([playing](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/playing.md#pick-a-voice)).

## [0.1.0] - 2026-11-21

### Added

- **ReBeep**, a TSR that plays DOS games' PC-speaker beeps on a Sound Blaster's OPL2 or OPL3 FM
  chip. It needs a 386 or better and Jemm 5.87 or later with its QPIEMU module
  ([getting started](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/getting-started.md)).
- **Five voices:** a faithful square wave (`/F`) or one of four FM patches (`/P:1` to `/P:4`:
  Organ, Flute, Brass, Bell), with the volume set by `/V`
  ([playing](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/playing.md#pick-a-voice)).
- **Nothing lost:** sounds the FM chip can't play still go to the real speaker, and `/R:0` mutes
  them. Pitches below 20 Hz stay silent, and `/L:1` plays them as a low note
  ([playing](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/playing.md#mute-the-leftover-speaker-sounds)).
- **Hotkeys:** Ctrl+Alt+B switches between the sound card and the speaker, and Ctrl+Alt+N cycles
  the voice. `/K` changes the keys
  ([playing](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/playing.md#hotkeys)).
- **Control at the prompt:** `/S` shows the status, `/OFF` and `/ON` pause and resume, and `/U`
  unloads. `LH REBEEP` loads it into upper memory, where it takes about 3.4 KB
  ([reference](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/reference.md)).
- **The package**, as a zip and a floppy image: `INSTALL` to install or update, `RBPLAY` to run one
  game with ReBeep, sample MS-DOS and FreeDOS boot menus, `RBTEST` to check your setup, and the
  `README.TXT` manual
  ([set up on a real PC](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/real-pc.md),
  [in 86Box](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/86box.md)).

### Known issues

- The hotkeys don't work in games that take over the keyboard, such as Grand Prix Circuit. Set the
  voice at the DOS prompt before you start them
  ([known conflicts](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/compatibility.md#known-conflicts)).
- Games with their own FM music need `REBEEP /OFF` first
  ([known conflicts](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/compatibility.md#known-conflicts)).
- Grand Prix Circuit hangs on FreeDOS 1.4, with or without ReBeep
  ([Grand Prix Circuit](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/compatibility.md#grand-prix-circuit)).
- On a card with only an OPL2, such as an AdLib, the faithful voice hasn't been checked by ear. If
  it sounds wrong, pick a patch, such as `REBEEP /P:1`
  ([playing](https://github.com/MetalHexx/rebeep/blob/main/docs/guide/playing.md#pick-a-voice)).
