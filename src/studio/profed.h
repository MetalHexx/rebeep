/* ReBeep Studio: the Profile screen's logic. `ProfEd` is the state the screen draws and the keys change, as `Editor` is
   for the synth screen: the focus, Folder, Name and Title, taking a patch into a sound, the marks and their count, saving
   by the rules below, and leaving with unsaved changes. Nothing here draws. A ProfEd is a static, never a local.
   SPDX-License-Identifier: MIT */
#ifndef RBSTUDIO_PROFED_H
#define RBSTUDIO_PROFED_H

#include "editor.h"
#include "proflib.h"

enum { PF_FOLDER, PF_NAME, PF_TITLE, PF_SOUNDS };         /* focus; PF_SOUNDS + n is sound n */
enum { PFC_FOLDER = 1, PFC_NAME = 2, PFC_TITLE = 4 };      /* changed fields */
enum { PICK_FACTORY = -1 };                                /* folder_pick while Folder reads FACTORY */
enum { PP_NONE, PP_LEAVE, PP_COPYMOVE, PP_REPLACE, PP_FIRSTCOPY, PP_FIRSTSAVE };   /* the prompt open */

typedef struct ProfEd {
    Profile pr;                         /* as edited; pr.folder and pr.name are the fields as they stand */
    char from_folder[9], from_name[9];  /* the profile on disk, the one To load names */
    char from_title[PROF_TITLE_LEN + 1];   /* its Title as read (or last saved), the mark's comparison */
    int factory;                        /* from_folder is FACTORY */
    int focus; unsigned changed;        /* PF_*, PFC_* */
    int folder_pick;                    /* Folder's choice: PICK_FACTORY, 0 USER, then pl->folders (1 to nfolders), then a new folder */
    const ProfLib *pl;                  /* the list profed_open was given: plib_dir and Folder's choices */
    char newfolder[9];                  /* a new folder's name, typed on Folder */
    int prompt, btn, pend;              /* PP_*, its focused button, the action it guards plus 1 */
    int move;                           /* the copy-or-move choice a replace prompt follows: 1 for Move */
    SayLine say[SAY_LINES]; int nsay;   /* a prompt's lines, worked out here as dialog_plan does */
    char msg[48]; int msgRole;          /* a refusal's reason, or what a save did */
    int help;                           /* the help is open */
    unsigned mods;                      /* MOD_* held, as the event stream last said */
    unsigned last_make;                 /* the last make event with no break since: a repeat of it is typematic */
    int saved;                          /* a save has succeeded since profed_open: the list must be read again */
    int relist;                         /* a save just made: Folder's pick is found again in the list read after it */
    int edit;                           /* the sound to open in the patch editor, plus 1; 0 for none. Set by Ctrl+E and kept while
                                           a save the gate asked for is under way: once no prompt is open, the loop opens it */
} ProfEd;

/* What profed_event and profed_press hand to the screen loop, which performs them with profed_act: PA_BACK leaves (asking
   first with unsaved changes), PA_CHOOSE is Enter on a sound (the loop shows the patch list), PA_PLAY is Space on one,
   PA_EDIT is Ctrl+E on one (the patch editor), PA_SAVE is Ctrl+S, PA_HELP is F1. PA_PICK plus 0 to 2 is a button of the
   open prompt chosen. profed_act only acts on PA_BACK, PA_SAVE, PA_EDIT, PA_HELP and PA_PICK; the loop does the rest. PA_SAVED is
   not an action: it is what profed_act returns after a save that succeeded and stays. */
enum { PA_NONE, PA_BACK, PA_CHOOSE, PA_PLAY, PA_EDIT, PA_SAVE, PA_HELP, PA_SAVED, PA_PICK };

/* What a cell of the Profile screen is, from the screen's own hit test (filled by scr_prof.c, as scr_syn.c fills a
   SynthHit): outside the prompt's window (a click there cancels), nothing, Folder's field and its two arrows, Name,
   Title, a sound (`n`) or a button of the open prompt (`n`). */
enum { PH_OUT = -1, PH_NONE, PH_FOLDER, PH_FOLDER_PREV, PH_FOLDER_NEXT, PH_NAME, PH_TITLE, PH_SOUND, PH_BUTTON };
typedef struct { int kind, n; } ProfHit;

/* Opens entry `i` of `pl` with prof_load into pe->pr (prof_init is called here: the first call allocates, later ones keep
   the buffers). The first sound has the focus. `pl` must outlive the screen and is read again in place after a save.
   Returns 0, or -1 with the reason in `err`. */
int profed_open(ProfEd *pe, const ProfLib *pl, int i, char *err, unsigned errlen);

/* One kbd event (INT 09h make or break) through the table: Ctrl, Alt and Shift as the stream said. While the help or a
   prompt is open it takes the keys alone. Up and Down move Folder, Name, Title, the sounds; Left and Right on Folder
   step its choices (ReBeep's own profile also offers FACTORY, ahead of USER, while Name, Title and every sound are as
   the file has them); a typed character or Backspace edits Name, Title or a new Folder (typing wins: Space types a
   space on Title and does nothing on Name or Folder); Enter on a sound is PA_CHOOSE, Space PA_PLAY (once per press: a
   typematic repeat of a held Space is PA_NONE), Ctrl+E PA_EDIT, Ctrl+S PA_SAVE, Esc PA_BACK, F1 PA_HELP. The piano is
   the screen loop's, and plays only while !profed_typing(pe) and no Ctrl or Alt is held (pe->mods). Returns a PA_*. */
int profed_event(ProfEd *pe, unsigned event);

/* A click, from the screen's hit test. With a prompt open only its buttons and the outside count (the outside is Cancel).
   Otherwise a field takes the focus, a Folder arrow steps it, a sound row takes the focus. Returns a PA_*. */
int profed_press(ProfEd *pe, const ProfHit *hit);

/* 1 while a field has the focus, so the piano and Space stay quiet. */
int profed_typing(const ProfEd *pe);

/* Performs a PA_BACK, PA_SAVE, PA_EDIT, PA_HELP or PA_PICK. Saving follows the rules: the player's own profile with only Title or
   sounds changed is written in place; Folder or Name changed opens Copy or move? (Copy writes the edits into the new
   place, Move then removes the old); ReBeep's own is copied to the fields' Folder and Name; a taken FOLDER\NAME opens
   the replace prompt first. A refusal (Name or a new Folder not valid, a new Folder that is FACTORY or USER, a Title not
   1 to 24 characters once trimmed, a file over 4,096 bytes) does nothing and says why in msg; a failed write keeps the old
   files and says why. After a save the screen shows the saved profile: from_* is the target, factory is 0, no mark is
   left. The caller then reads `pl` again in place (plib_open on the same ProfLib), and Folder's choice is found again
   in it at the next call. Returns 1 to leave (Esc without changes, a prompt's Discard, a save a leave was waiting for),
   PA_SAVED after a save that stays, else 0. `err` gets a failed copy's own reason, "" otherwise.

   PA_EDIT (the sound with the focus) is the gate to the patch editor, which changes only the player's own profiles. It sets
   `edit` and returns PA_EDIT when the editor may open now: the player's profile with nothing unsaved but the sound itself
   (that change goes into the editor with it). Otherwise it opens a prompt and returns 0: ReBeep's own profile gets
   PP_FIRSTCOPY (Save moves Folder to USER if it reads FACTORY, and saves the copy as Ctrl+S does, replace
   warning included), the player's with another sound or a field changed gets PP_FIRSTSAVE (Save runs the save flow,
   Copy or move included). A save the gate asked for that succeeds returns PA_SAVED and leaves `edit` set: the loop reads
   the profiles again, then opens the editor. Cancel and a refused or failed save clear `edit`. */
int profed_act(ProfEd *pe, const ProfLib *pl, int act, char *err, unsigned errlen);

/* The path of sound `n`'s patch file, <profile dir>\<PATCH>.RBP, into `path`: the profile's own folder (from_folder,
   from_name), never a bank. Returns 0, or -1 for an `n` out of range or when `len` is too small. */
int profed_sound_path(const ProfEd *pe, int n, char *path, unsigned len);

/* Hands the editor's sound back: sound `n` is `p` (both variants, has4 and octave, the voice's own file name kept) and is
   marked changed when `changed` is set, clean otherwise. Ignored for an `n` out of range. */
void profed_set_sound(ProfEd *pe, int n, const Patch *p, int changed);

/* Takes the patch `p` into sound `n`: both variants, has4 and octave, keeping the voice's own file name. The sound is
   marked changed only when the voice differs from that sound as saved (patch_equal against its file, re-read from
   profed_sound_path; one that cannot be read counts as different), and is clean when it does not. On ReBeep's own
   profile only a take that changes something is a change (Folder moves from FACTORY to USER); one that leaves everything as it
   was changes no mark and leaves Folder alone. Ignored for an `n` out of range. */
void profed_take(ProfEd *pe, int n, const Patch *p);

/* The factory profile the open profile started from, "" for none: ReBeep's own profile is its own (from_name), any other is
   what its file's ORIGIN= says (pr.origin). Never the Name or Folder fields, which are as the player is typing them. */
const char *profed_origin(const ProfEd *pe);

/* The count row 1 shows: changed fields plus changed sounds. */
int profed_unsaved(const ProfEd *pe);

/* "REBEEP /G:NAME" for ReBeep's own profile, "REBEEP /G:FOLDER\NAME" otherwise, from from_folder and from_name. */
void profed_load_line(const ProfEd *pe, char *buf, unsigned len);

/* The open prompt's title, its number of buttons and each button's text ("Save", "Discard", "Cancel"); NULL for no
   prompt or a button out of range. The last button is always Cancel. */
const char *profed_prompt_title(const ProfEd *pe);
int profed_buttons(const ProfEd *pe);
const char *profed_button(const ProfEd *pe, int n);

#endif
