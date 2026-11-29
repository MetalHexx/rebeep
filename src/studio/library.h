/* ReBeep Studio: the folder-based patch library. The program folder holds the FACTORY bank (FACTORY_DIR); the patches
   folder (PATCHES= in RBSTUDIO.CFG, else <program folder>\PATCHES) holds USER\ and the banks, one level deep. The
   library is read once per run (lib_open counts, lib_load reads) and kept up to date by lib_put after a save. The list
   that chooses a sound's patch may borrow one more bank, the factory profile a copy came from (the origin bank, below).
   SPDX-License-Identifier: MIT */
#ifndef RBSTUDIO_LIBRARY_H
#define RBSTUDIO_LIBRARY_H

#include "patch.h"

#define LIB_MAX 2048        /* patches listed at most; the rest are logged and left out */
#define LIB_MAX_BANKS 64    /* bank folders read besides FACTORY and USER; the rest are logged and left out */
#define LIB_DIR_LEN 160
#define FACTORY_DIR "FACTORY\\PATCHES"   /* the FACTORY bank's folder, under the program folder */
#define LIB_ORIGIN_FOLDER "*ORIGIN*"     /* the origin bank's Entry.folder: no real folder can have it (they are A-Z 0-9 _ -) */
#define LIB_ORIGIN_MAX 8       /* sounds in the origin bank: the most patches a profile plays */
#define LIB_ORIGIN_NAME 14     /* a sound's name, as long as a profile's NAME= */
#define LIB_LABEL_LEN 20       /* a bank's name as the list shows it, with its end: "GPC (FACTORY)" fits */

typedef struct {
    char folder[9];
    char name[9];
    unsigned char has4, octave;
} Entry;

/* One row of the origin bank: the patch file a sound plays, its voice's marks and the sound's name. */
typedef struct {
    char patch[9];
    char name[LIB_ORIGIN_NAME + 1];
    unsigned char has4, octave;
} OriginRow;

/* The origin bank, far: kept by the Library for as long as it heads the list. */
typedef struct {
    int count;                                       /* its entries: the first `count` of the list */
    char label[LIB_LABEL_LEN];                       /* its heading and its name in the switcher: "GPC (FACTORY)" */
    char dir[LIB_DIR_LEN];                           /* the profile's folder, without a trailing backslash: its patch files */
    char name[LIB_ORIGIN_MAX][LIB_ORIGIN_NAME + 1];  /* each entry's sound name */
} LibOrigin;

typedef struct {
    Entry __far *entries;   /* far: `cap` entries, sized to the files counted; lib_free releases it */
    int count, cap;
    int factory, user, banks;   /* patches in FACTORY, patches in USER, other bank folders read */
    int files;                  /* the .RBP files lib_open counted */
    int patches_missing;        /* a well-formed PATCHES= folder that does not exist */
    LibOrigin __far *origin;    /* the origin bank at the head of the list, or NULL (lib_origin_add) */
    char progdir[80];
    char patchdir[LIB_DIR_LEN];   /* the patches folder in use, without a trailing backslash */
} Library;

/* Settles the folders and counts the .RBP files with a valid name, reading none: fast, for the checks screen.
   `progdir` is the program folder with its trailing backslash ("" when unknown). `patchdir` is the raw PATCHES= value,
   or NULL or "" for the default; a value that is not a plain DOS path (see path_valid) is logged and ignored. Afterwards
   `factory`, `user` and `banks` are the counted files and the folders holding any, and `files` their sum. A Library is
   zeroed before its first open; opening again releases the old entries. Returns 0, or -1 when memory runs out. */
int lib_open(Library *lib, const char *progdir, const char *patchdir);

/* Reads every counted file, calling progress(done, total, arg) after each (and once more at the end if fewer files
   were found than counted), so it reaches the total; progress may be NULL. Order: FACTORY, USER, then banks by name;
   names sorted within a folder. An unreadable or invalid file is left out and logged with its reason, so lib_count can
   be below `files`. `factory`, `user` and `banks` become what was listed. Returns 0, or -1 when the library was not
   opened. */
int lib_load(Library *lib, void (*progress)(int done, int total, void *arg), void *arg);

/* After a save: lists `p` as FOLDER\<p->name> in its place (banks in list order, names sorted), replacing the entry of
   that name, starting a new bank in its sorted place. Returns its index, or -1 when the list holds LIB_MAX or memory
   runs out. */
int lib_put(Library *lib, const char *folder, const Patch *p);

/* The bank of entry i: its first entry and its patch count (a bank's entries are contiguous). 0 and 0 out of range. */
void lib_bank(const Library *lib, int i, int *first, int *count);

/* Do entries a and b share a bank? The one rule of a bank: folder names equal without regard to case. */
int lib_same_bank(const Library *lib, int a, int b);

/* The index after the last entry of the bank that starts at `first`, found by halving. */
int lib_bank_end(const Library *lib, int first);

/* The origin bank: `n` rows (1 to LIB_ORIGIN_MAX) put first in the list as a bank of their own headed `label`
   ("GPC (FACTORY)"), for the list that chooses a sound's patch. Its folder is LIB_ORIGIN_FOLDER, so it is a bank like any
   other to lib_same_bank and the list maths, and `dir` (the profile's folder, no trailing backslash) is where lib_path
   finds its files: <dir>\<patch>.RBP. Every index shifts up by `n`; count aside, the Library's counts do not change.
   Returns 0, or -1 with the list as it was: it has one already, nothing is open, `n` or a string is out of range, the
   list would pass LIB_MAX, or memory ran out. lib_origin_drop takes it away, and the list is as lib_load left it. */
int lib_origin_add(Library *lib, const char *dir, const char *label, const OriginRow *rows, int n);
void lib_origin_drop(Library *lib);

/* The entries at the head of the list that are the origin bank: 0 when there is none. */
int lib_origin_count(const Library *lib);

/* The name the list shows for the bank that starts at entry `first` (LIB_LABEL_LEN bytes): the origin bank's label, else
   the entry's folder. */
void lib_bank_label(const Library *lib, int first, char *out);

/* The sound name shown beside entry i (LIB_ORIGIN_NAME + 1 bytes): "" unless i is in the origin bank. */
void lib_origin_name(const Library *lib, int i, char *out);

/* Releases the entries, and the origin bank with them. */
void lib_free(Library *lib);

int lib_count(const Library *lib);

/* The i-th entry in list order, or NULL out of range. */
const Entry __far *lib_entry(const Library *lib, int i);

/* "FOLDER\NAME" matches exactly; "NAME" is FACTORY's, never USER or another bank. Any case. Returns the index, or -1. */
int lib_find(const Library *lib, const char *spec);

/* The file path of entry i: under the patches folder, or, for an origin bank entry, in its profile's folder. Returns 0,
   or -1 when i is out of range or `len` is too small. */
int lib_path(const Library *lib, int i, char *path, unsigned len);

/* The path of FOLDER\NAME.RBP in the patches folder, whether or not it exists: USER or any bank but FACTORY, which is
   refused. Returns 0, or -1 for FACTORY or when `len` is too small. */
int lib_bank_path(const Library *lib, const char *folder, const char *name, char *path, unsigned len);

/* A patch or bank name: A-Z 0-9 _ -, 1 to 8 chars, at least one non-digit. */
int name_valid(const char *name);

/* A bank folder name: the same rule as name_valid. */
int folder_valid(const char *folder);

/* A PATCHES= value: an optional drive and colon, then \-separated components that are each a plain 8.3 name, no *,
   ? or .., at most 64 characters. */
int path_valid(const char *path);

/* Settles a folder setting as ReBeep's `dir_resolve` does, into `out` (`size` bytes): `value` (the raw PATCHES= or PROFILES=
   text) is upper-cased and, when relative, put under `progdir` (with its trailing backslash); none, or one that is not a
   path_valid path (logged under `key`), gives `progdir` plus `fallback`. No trailing backslash is left. Returns 1 when
   `value` was used. */
int lib_resolve_dir(const char *key, const char *value, const char *progdir, const char *fallback, char *out, size_t size);

#endif
