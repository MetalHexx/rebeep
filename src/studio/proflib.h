/* ReBeep Studio: the profiles. The program folder holds ReBeep's own at FACTORY\PROFILES\<NAME>; the profiles folder
   (PROFILES= in RBSTUDIO.CFG, else <program folder>\PROFILES) holds the player's at <FOLDER>\<NAME>, one level of
   folders. A profile is a folder <NAME> holding <NAME>.RBG and the .RBP patches it plays. The list is read once by
   plib_open and checked entry by entry; copy and remove are the two halves of a move. FACTORY is only ever read.
   SPDX-License-Identifier: MIT */
#ifndef RBSTUDIO_PROFLIB_H
#define RBSTUDIO_PROFLIB_H

#include "library.h"
#include "profile.h"

#define PLIB_MAX 256          /* profiles listed at most; the rest are logged and left out */
#define PLIB_MAX_FOLDERS 64   /* the player's folders read; the rest are logged and left out */

typedef struct {
    char folder[9], name[9], title[PROF_TITLE_LEN + 1];   /* the title is the file's [PROFILE] NAME=, or the name */
} ProfEntry;

typedef struct {
    ProfEntry __far *entries;   /* far: PLIB_MAX, FACTORY first, then USER, then the other folders by name; names sorted */
    int count, cap;
    int nfolders;
    char (__far *folders)[9];   /* far: PLIB_MAX_FOLDERS, the player's folders other than USER (empty ones too), by name */
    char progdir[80];
    char profdir[LIB_DIR_LEN];  /* the profiles folder, without a trailing backslash */
} ProfLib;

/* Settles the profiles folder and lists every profile the studio can open. `progdir` is the program folder with its
   trailing backslash ("" when unknown). `profiles_cfg` is the raw PROFILES= value, or NULL or "" for the default; a value
   that is not a plain DOS path (see path_valid) is logged and ignored. A folder that does not exist lists nothing. A
   FACTORY folder under the profiles folder, an invalid folder or profile name, and a profile prof_parse refuses (or one
   whose patches are not all there) are logged and left out. A ProfLib is zeroed before its first open; opening again
   releases the old one. Returns 0, or -1 when memory runs out. */
int plib_open(ProfLib *pl, const char *progdir, const char *profiles_cfg);

/* Releases the list. */
void plib_free(ProfLib *pl);

/* The i-th entry in list order, or NULL out of range. */
const ProfEntry __far *plib_entry(const ProfLib *pl, int i);

/* The index of FOLDER\NAME in any case, or -1. FACTORY's are "FACTORY\NAME". */
int plib_find(const ProfLib *pl, const char *folder, const char *name);

/* Fills `lib` with an Entry per profile of `pl`, in the same order: folder and name copied, no 4-OP mark, octave 0. The
   patch list's list maths (list_move, list_scroll, list_item_at, the view functions, lib_bank) then work on the profiles
   unchanged. A Library is zeroed before its first use; mirroring again releases the old entries, so it is rebuilt whenever
   `pl` is read again. lib_free releases it. Returns 0, or -1 when memory runs out. */
int plib_mirror(const ProfLib *pl, Library *lib);

/* The profile's own folder: <progdir>FACTORY\PROFILES\NAME for FACTORY, else <profdir>\FOLDER\NAME, listed or not.
   Folder and name must be valid (upper case, name_valid, no DOS device name). Returns 0, or -1 for a bad name or when
   `len` is too small. */
int plib_dir(const ProfLib *pl, const char *folder, const char *name, char *path, unsigned len);

/* Copies the profile folder FROM_FOLDER\FROM_NAME (FACTORY's too) to TO_FOLDER\TO_NAME under the profiles folder, making
   the folders: every file of it, with FROM_NAME.RBG as TO_NAME.RBG; the safe save's own NAME.$$$ and NAME.BAK files are not
   copied. When the target already holds a profile (its .RBG), the target's other files are deleted afterwards, so it ends
   up holding exactly the copy. The destination is never FACTORY, and never the source. A failure removes what the copy
   newly made, stops, and leaves the source alone: -1, with a reason in `err`. Returns 0 on success. */
int plib_copy(const ProfLib *pl, const char *from_folder, const char *from_name, const char *to_folder,
              const char *to_name, char *err, unsigned errlen);

/* The second half of a move, after plib_copy and the edits are saved: deletes the profile folder's files (the .RBG first,
   so a failure part way leaves no half profile in the list), then the folder, never its parent FOLDER, never FACTORY.
   Returns 0, or -1 (a name that is not valid, no such folder, a file that stays, a subfolder). */
int plib_remove(const ProfLib *pl, const char *folder, const char *name);

/* A new folder's name: valid, no DOS device name, and not FACTORY or USER. */
int prof_folder_valid(const char *folder);

#endif
