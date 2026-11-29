# Game profiles in the studio

A [game profile](playing.md#game-profiles) gives each part of a game its own patch. **Game Profiles**,
on the [studio](studio.md)'s main menu, opens, hears, changes, copies and edits one without a text
editor. To write the profile's rules, see [writing a game profile](profiles.md).

## The list

Choose **Game Profiles** on the main menu. Every profile the studio can see is listed by folder, with
its Name and its Title.

| Folder | Holds |
|---|---|
| `FACTORY` | The profiles that come with ReBeep, such as `GPC`. The studio never changes them |
| `USER` | Your own profiles, and the default place to save |
| Any other folder | Folders of yours, such as `HEXX\`. They show up once they hold a profile |

- Up, Down, PgUp, PgDn, Home and End move. Left and Right, or the arrows on the top border, switch
  between all the folders and each one.
- Enter, or a double click, opens the profile. Esc goes back to the menu.
- The lines under the list show the line to type for each folder: a bare `/G:GPC` is ReBeep's own,
  and yours takes its folder, `/G:USER\GPC2`.

## The Profile screen

It shows one profile.

- **Folder, Name and Title** are fields at the top. Up and Down move between them and the sounds.
  Type a Name or Title in place; on Folder, Left and Right pick `USER`, a folder you have, or a new
  one you type. On a profile that comes with ReBeep, `FACTORY` is a choice too, while nothing but
  Folder differs from the file: it leaves the profile unchanged, so Esc leaves without asking. Change
  a Name, Title or sound and `FACTORY` goes; change it back and `FACTORY` returns, though Folder stays
  where it is until you move it.
- **`To load:`** under the path shows the line that loads the profile as it is saved, such as
  `REBEEP /G:USER\GPC2`. It changes after a save, not as you type. The prompt on Ctrl+S shows the
  line for the new Folder and Name before you press Enter.
- **The sounds** are the profile's parts, each with when it plays: for `GPC`, the intro music, the
  menus, the engine, the start lights and the squeal.
- **Sounds play as you move.** The screen plays the selected sound at the pitch the game plays it as
  it opens and each time Up, Down or a click moves to another sound. **Space** plays it again. The keyboard is a piano, as in
  the patch editor. While Name or Title takes your typing, the keys type.
- A `*` marks what is changed and not saved yet: a field, a sound, and the count at the top right.

## Choose a patch

Press Enter on a sound to choose its patch from the patch list: ReBeep's own, `USER` and your other
folders. Each patch plays at the sound's pitch as you move to it, and the piano keys (Z to M and Q to P) play
the selected patch for as long as you hold them. Enter takes it, and Esc goes back
with nothing changed. The voice becomes the profile's own copy: the patch you took is not changed,
and a change to one never reaches the other.

A copy of a profile that comes with ReBeep also lists that profile's own sounds, first, as a bank
headed `GPC (FACTORY)`: a row for each sound, with its name beside the patch. Take one to put that
sound back as it shipped, without discarding the rest of your edit. Taking the patch a sound already
has saved leaves it unmarked, and ReBeep's own profile stays `FACTORY` until something really changes.
A copy made before ReBeep wrote this link, the `ORIGIN=` line in [the file](profiles.md#profile),
has no such bank. The list from the main menu never has it.

## Save

Ctrl+S saves the profile. What happens depends on whose it is:

| The profile | Ctrl+S |
|---|---|
| Your own, Folder and Name unchanged | Saves it. No question |
| Your own, with a new Folder or Name | Asks **Copy or move?**. Copy keeps the old one. Move renames it |
| One that comes with ReBeep, changed | Saves a copy in `USER`. ReBeep's own stays as it was |
| Any, nothing changed | Says `Nothing to save` and does nothing. Change something first |

The prompt says what it will do before you press Enter: `Copies:`, `Copy:`, `Move:` and `To load:`.
A `!` on a `Replaces:` line warns that the name is taken and Enter writes over it. A bad name or
Title, or a profile file over 4,096 bytes, is refused and nothing is saved: the reason shows in
colour at the right of the `To load:` row, such as `Title: 1 to 24 characters`.

Leaving with unsaved changes, with Esc, asks Save, Discard or Cancel. The copy of a profile that
comes with ReBeep is yours: `REBEEP /G:USER\GPC` loads it, and `REBEEP /G:GPC` still loads ReBeep's.

## Edit a sound

Press Ctrl+E on a sound to open the [patch editor](studio.md#edit-a-patch) on it, with the profile's
name and the sound's place (`3 of 6`) on the top row.

- PgUp and PgDn, or the top row's arrows, go through the profile's sounds.
- Ctrl+S saves the sound into the profile's folder at once. There is no Save dialog and no bank.
- Esc goes back to the profile, asking first when the sound has unsaved changes.
- If the profile has unsaved changes, or is one that comes with ReBeep, the studio first asks you
  to save your copy, so the editor only ever changes your own.

## With a mouse

Click a field to focus it, a Folder arrow to change the folder, a sound to select it, and a prompt's
button to press it. A double click on a sound is Enter. A click outside a prompt cancels it.

F1 shows the keys on each screen. Esc closes it.
