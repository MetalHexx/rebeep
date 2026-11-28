/* SPDX-License-Identifier: MIT */
#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "dos.h"
#include "library.h"
#include "log.h"
#include "proflib.h"

#define FACTORY_FOLDER "FACTORY"
#define USER_FOLDER "USER"
#define EXT_RBG ".RBG"
#define PLIB_FILES 64   /* files in one profile folder that a copy or a remove handles */
#define PATH_BUF (LIB_DIR_LEN + 40)

typedef char FileName[13];

/* The files of a folder, in a far block: an 8.3 name each. */
typedef struct {
    FileName __far *name;
    int count;
    int over;           /* more than PLIB_FILES were there */
    int skip_scratch;   /* leave out NAME.$$$ and NAME.BAK */
} FileList;

/* The scan in progress: dos_each's callbacks reach it here. */
static struct {
    ProfLib *pl;
    const char *dir;     /* the folder being read, no trailing backslash */
    const char *folder;  /* its name in the list */
    int from;            /* the first entry of that folder */
    int full_logged;
    int folders_over;
} scan;

static Profile scratch;   /* the scan's workspace: prof_parse over each .RBG, its text the read buffer */
static char src_dir[PATH_BUF];
static char dst_dir[PATH_BUF];
static char file_a[PATH_BUF];
static char file_b[PATH_BUF];
static char spec[PATH_BUF];
static unsigned char had[PLIB_FILES];   /* a copy's target files that were there before it */

static int refuse(char *err, unsigned errlen, const char *fmt, ...)
{
    va_list args;

    if (err == NULL || errlen == 0) return -1;
    va_start(args, fmt);
    vsnprintf(err, errlen, fmt, args);
    va_end(args);
    return -1;
}

static int is_device(const char *name)
{
    static const char *const devices[] = {"CON", "PRN", "AUX", "NUL", "COM1", "COM2", "COM3", "COM4", "LPT1", "LPT2", "LPT3", "CLOCK$"};
    unsigned i;

    for (i = 0; i < sizeof devices / sizeof devices[0]; i++) {
        if (stricmp(name, devices[i]) == 0) return 1;
    }
    return 0;
}

/* A folder or profile name: name_valid, and not a DOS device, which a path would open instead of making. */
static int name_ok(const char *name)
{
    return name_valid(name) && !is_device(name);
}

int prof_folder_valid(const char *folder)
{
    return name_ok(folder) && stricmp(folder, FACTORY_FOLDER) != 0 && stricmp(folder, USER_FOLDER) != 0;
}

/* out = <dir>\<name><ext>. Returns 0, or -1 when it does not fit. */
static int join(char *out, const char *dir, const char *name, const char *ext)
{
    int n = snprintf(out, PATH_BUF, "%s\\%s%s", dir, name, ext);

    return (n < 0 || n >= PATH_BUF) ? -1 : 0;
}

/* Appends `s` upper-cased to `out`; returns 0 when it does not fit. */
static int append_upper(char *out, size_t size, const char *s)
{
    size_t at = strlen(out);

    for (; *s != '\0'; s++) {
        if (at + 1 >= size) return 0;
        out[at++] = (*s >= 'a' && *s <= 'z') ? (char)(*s - 'a' + 'A') : *s;
    }
    out[at] = '\0';
    return 1;
}

/* Settles the profiles folder into pl->profdir, as the patches folder is settled from PATCHES=. */
static void resolve_profdir(ProfLib *pl, const char *value)
{
    int bad = value != NULL && value[0] != '\0' && !path_valid(value);
    int given = value != NULL && value[0] != '\0' && !bad;
    size_t n;

    if (bad) log_line("PROFILES=%.64s ignored: not a plain DOS path; using the default folder", value);
    pl->profdir[0] = '\0';
    if (given) {
        int absolute = value[1] == ':' || value[0] == '\\';

        if (!absolute) append_upper(pl->profdir, sizeof pl->profdir, pl->progdir);
        append_upper(pl->profdir, sizeof pl->profdir, value);
    } else {
        append_upper(pl->profdir, sizeof pl->profdir, pl->progdir);
        append_upper(pl->profdir, sizeof pl->profdir, "PROFILES");
    }
    n = strlen(pl->profdir);
    if (n > 0 && pl->profdir[n - 1] == '\\') pl->profdir[n - 1] = '\0';
}

int plib_dir(const ProfLib *pl, const char *folder, const char *name, char *path, unsigned len)
{
    int n;

    if (!name_ok(folder) || !name_ok(name)) return -1;
    if (strcmp(folder, FACTORY_FOLDER) == 0) {
        n = snprintf(path, len, "%s" PROFILES_FACTORY_DIR "\\%s", pl->progdir, name);
    } else {
        n = snprintf(path, len, "%s\\%s\\%s", pl->profdir, folder, name);
    }
    return (n < 0 || (unsigned)n >= len) ? -1 : 0;
}

/* Lists a profile, after its folder's earlier ones and in name order within it. */
static void add_entry(ProfLib *pl, const char *folder, const char *name, const char *title)
{
    ProfEntry e;
    int j;

    memset(&e, 0, sizeof e);
    strcpy(e.folder, folder);
    strcpy(e.name, name);
    strcpy(e.title, title);
    for (j = pl->count; j > scan.from && _fstrcmp(pl->entries[j - 1].name, name) > 0; j--) {
        pl->entries[j] = pl->entries[j - 1];
    }
    pl->entries[j] = e;
    pl->count++;
}

/* Reads and parses the profile whose folder is `pdir`, and looks for every patch it plays: the work of prof_load but for
   the voices. Returns 1 with the parse in `scratch`, or 0 after logging why the studio would refuse it. */
static int check_profile(const char *pdir, const char *folder, const char *name)
{
    char reason[80];
    char patch[9];
    long n;
    int i;

    join(file_a, pdir, name, EXT_RBG);
    n = dos_read_far(file_a, scratch.text, PROF_FILE_MAX + 1);
    if (n < 0) {
        log_line("%s\\%s: %s" EXT_RBG " cannot be read", folder, name, name);
        return 0;
    }
    if (prof_parse(scratch.text, (unsigned)n, &scratch, reason, sizeof reason) < 0) {
        log_line("%s\\%s: %s", folder, name, reason);
        return 0;
    }
    for (i = 0; i < scratch.nsounds; i++) {
        _fstrcpy(patch, scratch.sound[i].patch);
        join(file_a, pdir, patch, ".RBP");
        if (!dos_is_file(file_a)) {
            log_line("%s\\%s: %s.RBP is missing", folder, name, patch);
            return 0;
        }
    }
    return 1;
}

/* One folder of the folder being scanned: a profile when it holds NAME.RBG that the studio can open. */
static void take_profile(const char *name, void *arg)
{
    (void)arg;
    if (!name_ok(name)) {
        log_line("%s\\%s skipped: not a valid profile name", scan.folder, name);
        return;
    }
    if (join(dst_dir, scan.dir, name, "") < 0 || join(file_b, dst_dir, name, EXT_RBG) < 0 || !dos_is_file(file_b)) return;
    if (scan.pl->count >= PLIB_MAX) {
        if (!scan.full_logged) log_line("The profile list is full (%d); the rest are not listed", PLIB_MAX);
        scan.full_logged = 1;
        return;
    }
    if (!check_profile(dst_dir, scan.folder, name)) return;
    add_entry(scan.pl, scan.folder, name, scratch.title[0] != '\0' ? scratch.title : name);
}

/* Lists the profiles under `dir`, listed as folder `folder`. */
static void scan_folder(ProfLib *pl, const char *dir, const char *folder)
{
    scan.pl = pl;
    scan.dir = dir;
    scan.folder = folder;
    scan.from = pl->count;
    scan.full_logged = 0;
    snprintf(spec, sizeof spec, "%s\\*.*", dir);
    dos_each(spec, 1, take_profile, NULL);
}

/* One folder of the profiles folder: kept, in name order, unless it is USER (read on its own), FACTORY or not a name. */
static void take_folder(const char *name, void *arg)
{
    ProfLib *pl = (ProfLib *)arg;
    int i;

    if (stricmp(name, USER_FOLDER) == 0) return;
    if (stricmp(name, FACTORY_FOLDER) == 0) {
        log_line("Folder %s inside the profiles folder skipped: the name is reserved", name);
        return;
    }
    if (!name_ok(name)) {
        log_line("Folder %s skipped: not a valid folder name", name);
        return;
    }
    if (pl->nfolders == PLIB_MAX_FOLDERS) {
        scan.folders_over = 1;
        return;
    }
    for (i = pl->nfolders; i > 0 && _fstrcmp(pl->folders[i - 1], name) > 0; i--) _fstrcpy(pl->folders[i], pl->folders[i - 1]);
    _fstrcpy(pl->folders[i], name);
    pl->nfolders++;
}

int plib_open(ProfLib *pl, const char *progdir, const char *profiles_cfg)
{
    char folder[9];
    int i;

    plib_free(pl);
    memset(pl, 0, sizeof *pl);
    if (strlen(progdir) < sizeof pl->progdir) strcpy(pl->progdir, progdir);
    resolve_profdir(pl, profiles_cfg);
    pl->entries = (ProfEntry __far *)_fmalloc(sizeof(ProfEntry) * PLIB_MAX);
    pl->folders = _fmalloc(PLIB_MAX_FOLDERS * sizeof pl->folders[0]);
    if (pl->entries == NULL || pl->folders == NULL || prof_init(&scratch) < 0) {
        plib_free(pl);
        return -1;
    }
    pl->cap = PLIB_MAX;

    snprintf(src_dir, sizeof src_dir, "%s" PROFILES_FACTORY_DIR, pl->progdir);
    scan_folder(pl, src_dir, FACTORY_FOLDER);
    snprintf(src_dir, sizeof src_dir, "%s\\" USER_FOLDER, pl->profdir);
    scan_folder(pl, src_dir, USER_FOLDER);

    scan.folders_over = 0;
    snprintf(spec, sizeof spec, "%s\\*.*", pl->profdir);
    dos_each(spec, 1, take_folder, pl);
    if (scan.folders_over) log_line("More than %d folders in the profiles folder; the rest are not read", PLIB_MAX_FOLDERS);
    for (i = 0; i < pl->nfolders; i++) {
        _fstrcpy(folder, pl->folders[i]);
        snprintf(src_dir, sizeof src_dir, "%s\\%s", pl->profdir, folder);
        scan_folder(pl, src_dir, folder);
    }
    return 0;
}

void plib_free(ProfLib *pl)
{
    if (pl->entries != NULL) _ffree(pl->entries);
    if (pl->folders != NULL) _ffree(pl->folders);
    pl->entries = NULL;
    pl->folders = NULL;
    pl->count = 0;
    pl->cap = 0;
    pl->nfolders = 0;
    prof_free(&scratch);
}

const ProfEntry __far *plib_entry(const ProfLib *pl, int i)
{
    return (i >= 0 && i < pl->count) ? &pl->entries[i] : NULL;
}

int plib_mirror(const ProfLib *pl, Library *lib)
{
    Entry __far *rows;
    int i;

    lib_free(lib);
    rows = (Entry __far *)_fmalloc(sizeof(Entry) * (pl->count > 0 ? pl->count : 1));
    if (rows == NULL) return -1;
    for (i = 0; i < pl->count; i++) {
        Entry en;

        memset(&en, 0, sizeof en);
        _fstrcpy(en.folder, pl->entries[i].folder);
        _fstrcpy(en.name, pl->entries[i].name);
        rows[i] = en;
    }
    lib->entries = rows;
    lib->count = pl->count;
    lib->cap = pl->count > 0 ? pl->count : 1;
    return 0;
}

int plib_find(const ProfLib *pl, const char *folder, const char *name)
{
    int i;

    for (i = 0; i < pl->count; i++) {
        if (_fstricmp(pl->entries[i].folder, folder) == 0 && _fstricmp(pl->entries[i].name, name) == 0) return i;
    }
    return -1;
}

static void take_file(const char *name, void *arg)
{
    FileList *list = (FileList *)arg;
    const char *dot = strrchr(name, '.');

    if (list->skip_scratch && dot != NULL && (stricmp(dot, ".$$$") == 0 || stricmp(dot, ".BAK") == 0)) return;
    if (list->count == PLIB_FILES) {
        list->over = 1;
        return;
    }
    _fstrcpy(list->name[list->count++], name);
}

/* Lists the files of `dir`. Returns 0, or -1 when there are more than PLIB_FILES. */
static int list_files(FileList *list, const char *dir, int skip_scratch)
{
    list->count = 0;
    list->over = 0;
    list->skip_scratch = skip_scratch;
    snprintf(spec, sizeof spec, "%s\\*.*", dir);
    dos_each(spec, 0, take_file, list);
    return list->over ? -1 : 0;
}

/* The name a source file has in the copy: FROM_NAME.RBG becomes TO_NAME.RBG. */
static void target_name(const char *name, const char *from_rbg, const char *to_rbg, char *out)
{
    strcpy(out, stricmp(name, from_rbg) == 0 ? to_rbg : name);
}

static const char *why_text(int why)
{
    return why == DOS_WHY_FULL ? ": the disk is full" : why == DOS_WHY_PROTECTED ? ": the disk is write-protected" : "";
}

/* After a failed copy: deletes the first `upto` files it made, though not one it overwrote, and the folder if it made that. */
static void undo_copy(const FileList *src, int upto, const char *from_rbg, const char *to_rbg, int made)
{
    char name[13];
    char target[13];
    int i;

    for (i = 0; i < upto; i++) {
        if (had[i]) continue;
        _fstrcpy(name, src->name[i]);
        target_name(name, from_rbg, to_rbg, target);
        if (join(file_b, dst_dir, target, "") == 0) remove(file_b);
    }
    if (made) dos_remove_dir(dst_dir);
}

/* The copy from src_dir to dst_dir, both settled. */
static int copy_folder(const char *from_name, const char *to_name, FileList *src, FileList *old, char *err, unsigned errlen)
{
    char from_rbg[13];
    char to_rbg[13];
    char name[13];
    char target[13];
    char other[13];
    int replacing;
    int made;
    int why;
    int i;
    int j;

    sprintf(from_rbg, "%s" EXT_RBG, from_name);
    sprintf(to_rbg, "%s" EXT_RBG, to_name);
    if (list_files(src, src_dir, 1) < 0) return refuse(err, errlen, "%s has more than %d files", from_name, PLIB_FILES);
    join(file_a, dst_dir, to_rbg, "");
    replacing = dos_is_file(file_a);
    made = !dos_is_dir(dst_dir);
    if (replacing && list_files(old, dst_dir, 0) < 0) return refuse(err, errlen, "%s has more than %d files", to_name, PLIB_FILES);
    if (dos_make_dir(dst_dir) < 0) return refuse(err, errlen, "%s cannot be made%s", to_name, why_text(dos_write_why()));

    for (i = 0; i < src->count; i++) {
        _fstrcpy(name, src->name[i]);
        target_name(name, from_rbg, to_rbg, target);
        if (join(file_a, src_dir, name, "") < 0 || join(file_b, dst_dir, target, "") < 0) {
            undo_copy(src, i, from_rbg, to_rbg, made);
            return refuse(err, errlen, "%s: the path is too long", name);
        }
        had[i] = (unsigned char)dos_is_file(file_b);
        if (dos_copy_file(file_a, file_b) < 0) {
            why = dos_write_why();
            undo_copy(src, i, from_rbg, to_rbg, made);
            return refuse(err, errlen, "%s cannot be copied%s", name, why_text(why));
        }
    }
    if (!replacing) return 0;
    for (j = 0; j < old->count; j++) {
        int written = 0;

        _fstrcpy(other, old->name[j]);
        for (i = 0; i < src->count && !written; i++) {
            _fstrcpy(name, src->name[i]);
            target_name(name, from_rbg, to_rbg, target);
            written = stricmp(other, target) == 0;
        }
        if (written) continue;
        if (join(file_b, dst_dir, other, "") < 0) return refuse(err, errlen, "%s: the path is too long", other);
        if (!dos_is_file(file_b)) continue;   /* the save of a file over its own NAME.BAK has already taken that away */
        if (remove(file_b) != 0) return refuse(err, errlen, "%s of the replaced profile cannot be deleted", other);
    }
    return 0;
}

int plib_copy(const ProfLib *pl, const char *from_folder, const char *from_name, const char *to_folder,
              const char *to_name, char *err, unsigned errlen)
{
    FileName __far *block;
    FileList src;
    FileList old;
    int rc;

    if (!name_ok(from_folder) || !name_ok(from_name) || !name_ok(to_folder) || !name_ok(to_name) ||
        stricmp(to_folder, FACTORY_FOLDER) == 0) {
        return refuse(err, errlen, "not a valid folder or profile name");
    }
    if (stricmp(from_folder, to_folder) == 0 && stricmp(from_name, to_name) == 0) {
        return refuse(err, errlen, "a profile cannot be copied onto itself");
    }
    if (plib_dir(pl, from_folder, from_name, src_dir, sizeof src_dir) < 0 ||
        plib_dir(pl, to_folder, to_name, dst_dir, sizeof dst_dir) < 0) {
        return refuse(err, errlen, "the path is too long");
    }
    if (!dos_is_dir(src_dir)) return refuse(err, errlen, "%s\\%s is not there", from_folder, from_name);
    block = _fmalloc(2 * PLIB_FILES * sizeof(FileName));
    if (block == NULL) return refuse(err, errlen, "out of memory");
    src.name = block;
    old.name = block + PLIB_FILES;
    rc = copy_folder(from_name, to_name, &src, &old, err, errlen);
    _ffree(block);
    return rc;
}

int plib_remove(const ProfLib *pl, const char *folder, const char *name)
{
    FileName __far *block;
    FileList all;
    char file[13];
    char rbg[13];
    int rc = 0;
    int i;

    if (!name_ok(folder) || !name_ok(name) || stricmp(folder, FACTORY_FOLDER) == 0) return -1;
    if (plib_dir(pl, folder, name, src_dir, sizeof src_dir) < 0 || !dos_is_dir(src_dir)) return -1;
    block = _fmalloc(PLIB_FILES * sizeof(FileName));
    if (block == NULL) return -1;
    all.name = block;
    if (list_files(&all, src_dir, 0) < 0) {
        _ffree(block);
        return -1;
    }
    sprintf(rbg, "%s" EXT_RBG, name);
    if (join(file_a, src_dir, rbg, "") == 0 && dos_is_file(file_a) && remove(file_a) != 0) rc = -1;
    for (i = 0; i < all.count && rc == 0; i++) {
        _fstrcpy(file, all.name[i]);
        if (stricmp(file, rbg) == 0) continue;
        if (join(file_a, src_dir, file, "") < 0 || remove(file_a) != 0) rc = -1;
    }
    _ffree(block);
    return rc == 0 ? dos_remove_dir(src_dir) : -1;
}
