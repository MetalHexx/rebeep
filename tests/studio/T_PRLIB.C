/* The profiles list and moving profiles: the scan over a tree built on the DOSBox-X C: at run time (FACTORY, USER and
   other folders, in order, with titles; a broken profile, a reserved folder and bad names logged and left out), the
   folder paths, PROFILES=, the list limits, plib_copy and plib_remove as a copy, a rename, a move and a replace, a
   failed copy that leaves the original alone, and the names refused. */
#include <dos.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>

#include "testlib.h"
#include "../../src/studio/dos.h"
#include "../../src/studio/library.h"
#include "../../src/studio/log.h"
#include "../../src/studio/origin.h"
#include "../../src/studio/patch.h"
#include "../../src/studio/profile.h"
#include "../../src/studio/proflib.h"
#include "../../src/studio/screens.h"

#define PROG "\\PRLTREE\\PROG\\"
#define ROOT "PRLTREE\\PROG\\"
#define FACTORY_PROFILES ROOT "FACTORY\\PROFILES"
#define PROFILES ROOT "PROFILES"
#define LOG_PATH "PRLTREE.LOG"
#define BIG_LOG "PRBIG.LOG"
#define ORIGIN_LOG "PRLORG.LOG"
#define MADE_MAX 400

static ProfLib pl;
static ProfLib other;
static ProfLib sample;
static Library mirror;
static Library patches;   /* the patch list the origin bank joins */
static Library full;
static Entry before[3];   /* the patch list's entries and their paths before the bank */
static char before_path[3][100];
static char label[LIB_LABEL_LEN];
static Profile pr;
static Patch patch;
static char err[80];
static char text[2000];
static char path[100];
static char path_b[100];
static char listing[120];
static char names[80][13];
static int name_count;
static char (__far *made)[64];   /* the folders the run made, in order, for the tidy-up */
static int made_count;

static void note_dir(const char *dir)
{
    if (made_count < MADE_MAX) _fstrcpy(made[made_count++], dir);
}

/* Makes a folder and notes it and its parents for the tidy-up. */
static void make_dir(const char *dir)
{
    char prefix[64];
    size_t i;

    for (i = 1; dir[i - 1] != '\0'; i++) {
        if (dir[i] != '\\' && dir[i] != '\0') continue;
        memcpy(prefix, dir, i);
        prefix[i] = '\0';
        if (!dos_is_dir(prefix)) note_dir(prefix);
    }
    dos_make_dir(dir);
}

static void put_text(const char *file, const char *body)
{
    FILE *f = fopen(file, "wb");

    if (f != NULL) {
        fputs(body, f);
        fclose(f);
    }
}

static void put_patch(const char *file)
{
    memset(&patch, 0, sizeof patch);
    patch.octave = 4;
    patch.v2.op[0].v[P_AR] = 15;
    patch.v2.op[1].v[P_OL] = 63;
    patch_write(file, &patch);
}

/* A profile folder <dir>\<name> that plays p1 and p2 (either may be NULL), with its .RBP files when `files` is set. */
static void profile(const char *dir, const char *name, const char *title, const char *p1, const char *p2, int files)
{
    sprintf(path, "%s\\%s", dir, name);
    make_dir(path);
    if (files && p1 != NULL) {
        sprintf(path_b, "%s\\%s\\%s.RBP", dir, name, p1);
        put_patch(path_b);
    }
    if (files && p2 != NULL) {
        sprintf(path_b, "%s\\%s\\%s.RBP", dir, name, p2);
        put_patch(path_b);
    }
    strcpy(text, "[PROFILE]\r\nFORMAT=1\r\n");
    if (title != NULL) sprintf(text + strlen(text), "NAME=%s\r\n", title);
    if (p1 != NULL) sprintf(text + strlen(text), "[RULE]\r\nSTEP=NOTE\r\nPATCH=%s\r\n", p1);
    if (p2 != NULL) sprintf(text + strlen(text), "[RULE]\r\nSTEP=NOTE\r\nPATCH=%s\r\n", p2);
    sprintf(path_b, "%s\\%s\\%s.RBG", dir, name, name);
    put_text(path_b, text);
}

static void build_tree(void)
{
    profile(FACTORY_PROFILES, "ALPHA", "Alpha game", "ENGINE", "BELL", 1);
    put_text(FACTORY_PROFILES "\\ALPHA\\NOTES.TXT", "notes");
    put_text(FACTORY_PROFILES "\\ALPHA\\ALPHA.$$$", "a crash left this");
    put_text(FACTORY_PROFILES "\\ALPHA\\ALPHA.BAK", "and this");
    profile(FACTORY_PROFILES, "BETA", NULL, "ENGINE", NULL, 1);
    profile(FACTORY_PROFILES, "BADF", "No patch", "ENGINE", NULL, 0);
    make_dir(FACTORY_PROFILES "\\NODIR");

    profile(PROFILES "\\USER", "MINE", "Mine", "ENGINE", NULL, 1);
    profile(PROFILES "\\USER", "ZED", "Zed game", "ENGINE", "ZZ", 1);
    profile(PROFILES "\\USER", "12", "Digits only", "ENGINE", NULL, 1);
    make_dir(PROFILES "\\USER\\NOTPROF");
    make_dir(PROFILES "\\USER\\BADSND");
    put_text(PROFILES "\\USER\\BADSND\\BADSND.RBG", "[PROFILE]\r\nFORMAT=1\r\n[SOUND]\r\nPATCH=NOPE\r\n");
    profile(PROFILES "\\FACTORY", "HACK", "Hacked", "ENGINE", NULL, 1);
    profile(PROFILES "\\GAMES", "GAME1", "Game one", "OLD", NULL, 1);
    make_dir(PROFILES "\\GAMES\\GAME2");
    put_text(PROFILES "\\GAMES\\GAME2\\GAME2.RBG", "[PROFILE\r\nFORMAT=1\r\n");
    profile(PROFILES "\\AGAIN", "A1", "Again one", NULL, NULL, 0);
    make_dir(PROFILES "\\EMPTY");
    profile(PROFILES "\\BAD.FLD", "X1", "Bad folder", NULL, NULL, 0);
    make_dir(ROOT "OTHERPR\\USER");
    profile(ROOT "OTHERPR\\USER", "OTHER1", "Other root", NULL, NULL, 0);
    make_dir("PRLTREE\\EMPTYDIR");
}

static int at(const ProfLib *l, int i, const char *folder, const char *name, const char *title)
{
    const ProfEntry __far *e = plib_entry(l, i);

    return e != NULL && _fstrcmp(e->folder, folder) == 0 && _fstrcmp(e->name, name) == 0 && _fstrcmp(e->title, title) == 0;
}

static int entry_is(const Library *l, int i, const char *folder, const char *name)
{
    const Entry __far *e = lib_entry(l, i);

    return e != NULL && _fstrcmp(e->folder, folder) == 0 && _fstrcmp(e->name, name) == 0;
}

/* Four profiles in three folders, as the Profiles list's sample shows them, with no disk: FACTORY, USER (two) and HEXX. */
static void fill_sample(ProfLib *l)
{
    static const char *const rows[4][3] = {
        {"FACTORY", "GPC", "Grand Prix Circuit"}, {"USER", "GPC2", "Grand Prix, loud engine"},
        {"USER", "GPCSOFT", "Grand Prix, soft squeal"}, {"HEXX", "GPC", "Grand Prix, quiet race"}
    };
    int i;

    memset(l, 0, sizeof *l);
    l->entries = (ProfEntry __far *)_fmalloc(sizeof(ProfEntry) * 4);
    for (i = 0; i < 4; i++) {
        _fstrcpy(l->entries[i].folder, rows[i][0]);
        _fstrcpy(l->entries[i].name, rows[i][1]);
        _fstrcpy(l->entries[i].title, rows[i][2]);
    }
    l->count = l->cap = 4;
}

static void take_name(const char *name, void *arg)
{
    (void)arg;
    if (name_count < 80) strcpy(names[name_count++], name);
}

/* The files of `dir` as "A B C", sorted. */
static const char *files_in(const char *dir)
{
    char held[13];
    int i;
    int j;

    name_count = 0;
    sprintf(path, "%s\\*.*", dir);
    dos_each(path, 0, take_name, NULL);
    for (i = 1; i < name_count; i++) {
        strcpy(held, names[i]);
        for (j = i - 1; j >= 0 && strcmp(names[j], held) > 0; j--) strcpy(names[j + 1], names[j]);
        strcpy(names[j + 1], held);
    }
    listing[0] = '\0';
    for (i = 0; i < name_count; i++) sprintf(listing + strlen(listing), i == 0 ? "%s" : " %s", names[i]);
    return listing;
}

static long slurp(const char *file, char *dst, unsigned max)
{
    return dos_read_file(file, dst, max);
}

static int same_file(const char *a, const char *b)
{
    static char one[600];
    static char two[600];
    long na = slurp(a, one, sizeof one);
    long nb = slurp(b, two, sizeof two);

    return na >= 0 && na == nb && memcmp(one, two, (size_t)na) == 0;
}

static int read_log(const char *file)
{
    FILE *f = fopen(file, "rb");
    long n = f != NULL ? (long)fread(text, 1, sizeof text - 1, f) : 0;

    if (f != NULL) fclose(f);
    text[n] = '\0';
    return (int)n;
}

static void tidy_dir(const char *dir)
{
    int i;

    name_count = 0;
    sprintf(path, "%s\\*.*", dir);
    dos_each(path, 0, take_name, NULL);
    for (i = 0; i < name_count; i++) {
        sprintf(path_b, "%s\\%s", dir, names[i]);
        _dos_setfileattr(path_b, _A_NORMAL);
        remove(path_b);
    }
    dos_remove_dir(dir);
}

int main(void)
{
    char dirbuf[100];
    int i;
    int k;
    int first;
    int count;
    int cap;
    int ok;

    made = _fmalloc(MADE_MAX * sizeof made[0]);

    t_case("folder names: the reserved and the DOS devices");
    t_check(made != NULL, "memory for the tidy-up");
    t_check(prof_folder_valid("MYGAMES") && prof_folder_valid("A1") && prof_folder_valid("COM5") && prof_folder_valid("LPT4"), "plain names");
    t_check(!prof_folder_valid("FACTORY") && !prof_folder_valid("USER"), "FACTORY and USER are not new folders");
    t_check(!prof_folder_valid("CON") && !prof_folder_valid("PRN") && !prof_folder_valid("AUX") && !prof_folder_valid("NUL"), "CON PRN AUX NUL");
    t_check(!prof_folder_valid("COM1") && !prof_folder_valid("COM4") && !prof_folder_valid("LPT1") && !prof_folder_valid("LPT3") &&
            !prof_folder_valid("CLOCK$"), "COM1-4, LPT1-3 and CLOCK$");
    t_check(!prof_folder_valid("") && !prof_folder_valid("12") && !prof_folder_valid("lower") && !prof_folder_valid("A.B") &&
            !prof_folder_valid("A B") && !prof_folder_valid("A\\B") && !prof_folder_valid("..") && !prof_folder_valid("TOOLONGNAME"),
            "and everything name_valid refuses");

    build_tree();
    log_open(LOG_PATH);

    t_case("plib_open: FACTORY, USER, then the folders by name");
    t_checkl(plib_open(&pl, PROG, NULL), 0, "open");
    log_close();
    t_checkl(pl.count, 6, "six profiles");
    t_check(at(&pl, 0, "FACTORY", "ALPHA", "Alpha game") && at(&pl, 1, "FACTORY", "BETA", "BETA"), "FACTORY first, sorted, a title or the name");
    t_check(at(&pl, 2, "USER", "MINE", "Mine") && at(&pl, 3, "USER", "ZED", "Zed game"), "USER next");
    t_check(at(&pl, 4, "AGAIN", "A1", "Again one") && at(&pl, 5, "GAMES", "GAME1", "Game one"), "then the folders by name");
    t_check(plib_entry(&pl, 6) == NULL && plib_entry(&pl, -1) == NULL, "out of range is NULL");
    t_checkl(pl.nfolders, 3, "the player's folders but USER");
    t_check(_fstrcmp(pl.folders[0], "AGAIN") == 0 && _fstrcmp(pl.folders[1], "EMPTY") == 0 && _fstrcmp(pl.folders[2], "GAMES") == 0,
            "by name, an empty one too, never FACTORY or an invalid name");
    t_check(strcmp(pl.profdir, "\\PRLTREE\\PROG\\PROFILES") == 0, pl.profdir);

    t_case("plib_open: what it logs and leaves out");
    read_log(LOG_PATH);
    t_check(strstr(text, "FACTORY\\BADF") != NULL && strstr(text, "ENGINE.RBP is missing") != NULL, "a profile whose patch is missing");
    t_check(strstr(text, "Folder FACTORY") != NULL && strstr(text, "reserved") != NULL, "the FACTORY folder under PROFILES");
    t_check(strstr(text, "USER\\12") != NULL && strstr(text, "not a valid profile name") != NULL, "a bad profile name");
    t_check(strstr(text, "USER\\BADSND") != NULL && strstr(text, "NOPE: not a patch this profile plays") != NULL, "a bad [SOUND]");
    t_check(strstr(text, "GAMES\\GAME2") != NULL && strstr(text, "bad section header") != NULL, "a bad .RBG");
    t_check(strstr(text, "BAD.FLD") != NULL && strstr(text, "not a valid folder name") != NULL, "a bad folder name");
    t_check(strstr(text, "NODIR") == NULL && strstr(text, "NOTPROF") == NULL && strstr(text, "EMPTY") == NULL && strstr(text, "USER skipped") == NULL,
            "a folder with no .RBG, an empty folder and USER itself are not complaints");
    t_check(plib_find(&pl, "FACTORY", "BADF") < 0 && plib_find(&pl, "FACTORY", "HACK") < 0 && plib_find(&pl, "USER", "12") < 0 &&
            plib_find(&pl, "USER", "BADSND") < 0 && plib_find(&pl, "GAMES", "GAME2") < 0 && plib_find(&pl, "BAD.FLD", "X1") < 0, "none is listed");

    t_case("plib_find and plib_entry");
    t_checkl(plib_find(&pl, "FACTORY", "ALPHA"), 0, "FACTORY\\ALPHA");
    t_checkl(plib_find(&pl, "user", "mine"), 2, "in any case");
    t_checkl(plib_find(&pl, "GAMES", "GAME1"), 5, "another folder");
    t_checkl(plib_find(&pl, "USER", "ALPHA"), -1, "no USER copy yet");
    t_checkl(plib_find(&pl, "", ""), -1, "nothing for nothing");

    t_case("plib_mirror: the list maths over a ProfLib");
    t_checkl(plib_mirror(&pl, &mirror), 0, "mirror the scanned list");
    t_checkl(lib_count(&mirror), pl.count, "one entry each");
    for (i = 0; i < pl.count; i++) {
        const Entry __far *en = lib_entry(&mirror, i);

        if (en == NULL || _fstrcmp(en->folder, pl.entries[i].folder) != 0 || _fstrcmp(en->name, pl.entries[i].name) != 0 ||
            en->has4 != 0 || en->octave != 0) {
            t_check(0, "folder and name copied in order, no 4-OP mark, octave 0");
            break;
        }
    }
    lib_bank(&mirror, 2, &first, &count);
    t_check(first == 2 && count == 2, "USER is a bank of two");
    t_checkl(plib_mirror(&pl, &mirror), 0, "mirror again");
    t_checkl(lib_count(&mirror), pl.count, "the old entries are released, not added to");
    lib_free(&mirror);

    fill_sample(&sample);
    t_checkl(plib_mirror(&sample, &mirror), 0, "mirror three folders");
    t_checkl(list_views(&mirror), 4, "All and three folders");
    t_checkl(list_view_step(&mirror, 0, 1), 1, "Right from All is FACTORY");
    t_checkl(list_view_step(&mirror, 0, -1), 3, "Left from All wraps to HEXX");
    t_checkl(list_view_pick(&mirror, 2, 0), 1, "USER does not list FACTORY's: its first");
    t_checkl(list_view_pick(&mirror, 2, 2), 2, "USER lists its own");
    t_checkl(list_view_back(&mirror, 2, 3), 3, "back to All's bank view of the selection: HEXX");
    t_checkl(list_move(&mirror, 0, 0, LIST_DOWN), 1, "Down");
    t_checkl(list_move(&mirror, 2, 2, LIST_DOWN), 2, "Down stops at the folder's last");
    t_checkl(list_move(&mirror, 0, 0, LIST_END), 3, "End");
    t_checkl(list_move(&mirror, 2, 2, LIST_HOME), 1, "Home in USER");
    t_checkl(list_item_at(&mirror, 0, 0, 10, 5), 0, "All: the first profile is under its folder's rule");
    t_checkl(list_item_at(&mirror, 0, 0, 10, 4), -1, "All: the rule is no profile");
    t_checkl(list_item_at(&mirror, 0, 0, 10, 8), 2, "All: USER's second");
    t_checkl(list_item_at(&mirror, 2, 0, 10, 5), 2, "USER view has no rules");
    t_checkl(list_arrow_at(&mirror, 0, 4, 2), -1, "the left arrow");
    t_checkl(list_arrow_at(&mirror, 0, 10, 2), 1, "the right arrow after All");
    t_checkl(list_scroll(&mirror, 0, 3, 0), 0, "four profiles and three rules fit");
    lib_free(&mirror);
    plib_free(&sample);

    t_checkl(plib_mirror(&other, &mirror), 0, "an empty list mirrors");
    t_checkl(lib_count(&mirror), 0, "to nothing");
    t_checkl(list_views(&mirror), 1, "one view");
    t_checkl(list_move(&mirror, 0, 0, LIST_DOWN), 0, "nothing to move to");
    lib_free(&mirror);

    t_case("plib_dir");
    t_checkl(plib_dir(&pl, "FACTORY", "ALPHA", path, sizeof path), 0, "FACTORY");
    t_check(strcmp(path, "\\PRLTREE\\PROG\\FACTORY\\PROFILES\\ALPHA") == 0, path);
    t_checkl(plib_dir(&pl, "USER", "MINE", path, sizeof path), 0, "USER");
    t_check(strcmp(path, "\\PRLTREE\\PROG\\PROFILES\\USER\\MINE") == 0, path);
    t_checkl(plib_dir(&pl, "GAMES", "NEW", path, sizeof path), 0, "another folder, listed or not");
    t_check(strcmp(path, "\\PRLTREE\\PROG\\PROFILES\\GAMES\\NEW") == 0, path);
    t_checkl(plib_dir(&pl, "USER", "MINE", path, 10), -1, "a short buffer");
    t_check(plib_dir(&pl, "USER", "mine", path, sizeof path) < 0 && plib_dir(&pl, "USER", "..", path, sizeof path) < 0 &&
            plib_dir(&pl, "USER\\X", "MINE", path, sizeof path) < 0 && plib_dir(&pl, "USER", "CON", path, sizeof path) < 0 &&
            plib_dir(&pl, "COM1", "MINE", path, sizeof path) < 0 && plib_dir(&pl, "..", "MINE", path, sizeof path) < 0 &&
            plib_dir(&pl, "USER", "", path, sizeof path) < 0, "names that are not valid");

    t_case("PROFILES= rules");
    t_checkl(plib_open(&other, PROG, "PROFILES"), 0, "a relative path is under the program folder");
    t_check(strcmp(other.profdir, "\\PRLTREE\\PROG\\PROFILES") == 0 && other.count == 6, other.profdir);
    t_checkl(plib_open(&other, PROG, "OTHERPR"), 0, "another folder");
    t_check(strcmp(other.profdir, "\\PRLTREE\\PROG\\OTHERPR") == 0, other.profdir);
    t_check(other.count == 3 && at(&other, 2, "USER", "OTHER1", "Other root"), "its own USER, and FACTORY's");
    t_checkl(plib_open(&other, PROG, "\\PRLTREE\\PROG\\OTHERPR\\"), 0, "a rooted path, a trailing backslash");
    t_check(strcmp(other.profdir, "\\PRLTREE\\PROG\\OTHERPR") == 0 && other.count == 3, other.profdir);
    t_checkl(plib_open(&other, PROG, "\\PRLTREE\\EMPTYDIR"), 0, "an empty folder");
    t_check(other.count == 2 && other.nfolders == 0, "lists just FACTORY");
    t_checkl(plib_open(&other, PROG, "\\PRLTREE\\NOPE"), 0, "a folder that does not exist");
    t_check(other.count == 2, "lists just FACTORY");
    t_checkl(plib_open(&other, PROG, "..\\OUT"), 0, "a path with ..");
    t_check(strcmp(other.profdir, "\\PRLTREE\\PROG\\PROFILES") == 0 && other.count == 6, "falls back to the default folder");
    t_checkl(plib_open(&other, PROG, "A*"), 0, "a wildcard");
    t_check(strcmp(other.profdir, "\\PRLTREE\\PROG\\PROFILES") == 0, "falls back too");
    t_checkl(plib_open(&other, PROG, ""), 0, "an empty value");
    t_check(strcmp(other.profdir, "\\PRLTREE\\PROG\\PROFILES") == 0, "is the default");
    t_checkl(plib_open(&other, "", NULL), 0, "no program folder: the staged factory profiles, beside the program");
    t_check(strcmp(other.profdir, "PROFILES") == 0 && other.count == 1 && at(&other, 0, "FACTORY", "GPC", "Grand Prix Circuit"), other.profdir);
    plib_free(&other);

    t_case("plib_copy: FACTORY to USER");
    note_dir(PROFILES "\\USER\\ALPHA2");
    t_checkl(plib_copy(&pl, "FACTORY", "ALPHA", "USER", "ALPHA2", err, sizeof err), 0, err);
    t_check(strcmp(files_in(PROFILES "\\USER\\ALPHA2"), "ALPHA2.RBG BELL.RBP ENGINE.RBP NOTES.TXT") == 0, listing);
    t_check(same_file(PROFILES "\\USER\\ALPHA2\\ALPHA2.RBG", FACTORY_PROFILES "\\ALPHA\\ALPHA.RBG"), "ALPHA.RBG came over as ALPHA2.RBG, the same bytes");
    t_check(same_file(PROFILES "\\USER\\ALPHA2\\ENGINE.RBP", FACTORY_PROFILES "\\ALPHA\\ENGINE.RBP") &&
            same_file(PROFILES "\\USER\\ALPHA2\\NOTES.TXT", FACTORY_PROFILES "\\ALPHA\\NOTES.TXT"), "the other files too, whatever they are");
    t_check(strcmp(files_in(FACTORY_PROFILES "\\ALPHA"), "ALPHA.$$$ ALPHA.BAK ALPHA.RBG BELL.RBP ENGINE.RBP NOTES.TXT") == 0, listing);
    t_checkl(plib_open(&pl, PROG, NULL), 0, "open again");
    t_checkl(plib_find(&pl, "USER", "ALPHA2"), 2, "listed in USER, in name order");
    t_check(at(&pl, 2, "USER", "ALPHA2", "Alpha game"), "with the title it had");

    t_case("a move: copy, write the edits into the new folder, remove the old");
    t_checkl(prof_init(&pr), 0, "init");
    t_checkl(plib_dir(&pl, "USER", "ALPHA2", dirbuf, sizeof dirbuf), 0, "dir");
    t_checkl(prof_load(&pr, dirbuf, "USER", "ALPHA2", err, sizeof err), 0, err);
    note_dir(PROFILES "\\USER\\ALPHA3");
    t_checkl(plib_copy(&pl, "USER", "ALPHA2", "USER", "ALPHA3", err, sizeof err), 0, err);
    strcpy(pr.name, "ALPHA3");
    strcpy(pr.title, "Alpha three");
    pr.sound[0].voice.v2.op[0].v[P_AR] = 7;
    pr.sound[0].changed = 1;
    t_checkl(plib_dir(&pl, "USER", "ALPHA3", dirbuf, sizeof dirbuf), 0, "dir");
    t_checkl(prof_write(&pr, dirbuf), 0, "write");
    t_checkl(plib_remove(&pl, "USER", "ALPHA2"), 0, "remove the old");
    t_check(!dos_is_dir(PROFILES "\\USER\\ALPHA2") && dos_is_dir(PROFILES "\\USER"), "its folder is gone, USER stays");
    t_check(strcmp(files_in(PROFILES "\\USER\\ALPHA3"), "ALPHA3.RBG BELL.RBP ENGINE.RBP NOTES.TXT") == 0, listing);
    t_checkl(plib_open(&pl, PROG, NULL), 0, "open again");
    t_check(plib_find(&pl, "USER", "ALPHA2") < 0 && at(&pl, plib_find(&pl, "USER", "ALPHA3"), "USER", "ALPHA3", "Alpha three"), "the new one is listed");
    t_checkl(prof_load(&pr, dirbuf, "USER", "ALPHA3", err, sizeof err), 0, err);
    t_checkl(pr.nsounds, 2, "and opens");
    prof_free(&pr);

    t_case("a move to a folder that does not exist yet");
    note_dir(PROFILES "\\NEWF");
    note_dir(PROFILES "\\NEWF\\ZED");
    t_checkl(plib_copy(&pl, "USER", "ZED", "NEWF", "ZED", err, sizeof err), 0, err);
    t_check(strcmp(files_in(PROFILES "\\NEWF\\ZED"), "ENGINE.RBP ZED.RBG ZZ.RBP") == 0, listing);
    t_checkl(plib_remove(&pl, "NEWF", "ZED"), 0, "remove it again");
    t_check(!dos_is_dir(PROFILES "\\NEWF\\ZED") && dos_is_dir(PROFILES "\\NEWF"), "the folder is left, though empty");
    dos_remove_dir(PROFILES "\\NEWF");

    t_case("a failed copy leaves the original untouched");
    make_dir(PROFILES "\\GAMES\\TRAP");
    put_text(PROFILES "\\GAMES\\TRAP\\ZZ.$$$", "in the way");
    _dos_setfileattr(PROFILES "\\GAMES\\TRAP\\ZZ.$$$", _A_RDONLY);
    t_checkl(plib_copy(&pl, "USER", "ZED", "GAMES", "TRAP", err, sizeof err), -1, "the copy fails");
    t_check(strstr(err, "ZZ.RBP") != NULL, err);
    t_check(strcmp(files_in(PROFILES "\\USER\\ZED"), "ENGINE.RBP ZED.RBG ZZ.RBP") == 0, "the source has all its files");
    t_checkl(prof_init(&pr), 0, "init");
    t_checkl(prof_load(&pr, PROFILES "\\USER\\ZED", "USER", "ZED", err, sizeof err), 0, err);
    t_check(strcmp(pr.title, "Zed game") == 0, "and still opens");
    prof_free(&pr);
    t_check(strcmp(files_in(PROFILES "\\GAMES\\TRAP"), "ZZ.$$$") == 0, "the target holds nothing the copy made");
    _dos_setfileattr(PROFILES "\\GAMES\\TRAP\\ZZ.$$$", _A_NORMAL);
    remove(PROFILES "\\GAMES\\TRAP\\ZZ.$$$");

    t_case("a copy onto a profile leaves exactly the new profile's files");
    put_text(PROFILES "\\GAMES\\GAME1\\EXTRA.TXT", "left over");
    put_text(PROFILES "\\GAMES\\GAME1\\GAME1.BAK", "left over");
    t_check(strcmp(files_in(PROFILES "\\GAMES\\GAME1"), "EXTRA.TXT GAME1.BAK GAME1.RBG OLD.RBP") == 0, listing);
    t_checkl(plib_copy(&pl, "USER", "ZED", "GAMES", "GAME1", err, sizeof err), 0, err);
    t_check(strcmp(files_in(PROFILES "\\GAMES\\GAME1"), "ENGINE.RBP GAME1.RBG ZZ.RBP") == 0, listing);
    t_check(same_file(PROFILES "\\GAMES\\GAME1\\GAME1.RBG", PROFILES "\\USER\\ZED\\ZED.RBG"), "GAME1.RBG is ZED's .RBG");
    t_check(strcmp(files_in(PROFILES "\\USER\\ZED"), "ENGINE.RBP ZED.RBG ZZ.RBP") == 0, "ZED is as it was");
    t_checkl(plib_open(&pl, PROG, NULL), 0, "open again");
    t_check(at(&pl, plib_find(&pl, "GAMES", "GAME1"), "GAMES", "GAME1", "Zed game"), "the profile there is the new one");

    t_case("plib_copy and plib_remove refuse bad names and FACTORY");
    t_checkl(plib_copy(&pl, "USER", "MINE", "FACTORY", "NEWP", err, sizeof err), -1, "into FACTORY");
    t_check(!dos_is_dir(PROFILES "\\FACTORY\\NEWP") && !dos_is_dir(FACTORY_PROFILES "\\NEWP"), "nothing is made");
    t_checkl(plib_copy(&pl, "USER", "MINE", "USER", "MINE", err, sizeof err), -1, "onto itself");
    t_checkl(plib_copy(&pl, "USER", "MINE", "USER", "COM1", err, sizeof err), -1, "to a DOS device's name");
    t_checkl(plib_copy(&pl, "USER", "MINE", "CON", "MINE", err, sizeof err), -1, "to a DOS device's folder");
    t_checkl(plib_copy(&pl, "USER", "MINE", "USER", "mine2", err, sizeof err), -1, "to a name in lower case");
    t_checkl(plib_copy(&pl, "USER", "MINE", "..", "MINE", err, sizeof err), -1, "to a folder named ..");
    t_checkl(plib_copy(&pl, "USER", "MINE", "USER", "A\\B", err, sizeof err), -1, "to a name with a backslash");
    t_checkl(plib_copy(&pl, "USER\\X", "MINE", "USER", "NEWP", err, sizeof err), -1, "from a folder with a backslash");
    t_checkl(plib_copy(&pl, "USER", "NOPE", "USER", "NEWP", err, sizeof err), -1, "a source that is not there");
    t_check(strstr(err, "USER\\NOPE") != NULL && !dos_is_dir(PROFILES "\\USER\\NEWP"), err);
    t_checkl(plib_remove(&pl, "FACTORY", "ALPHA"), -1, "FACTORY is never removed");
    t_check(dos_is_file(FACTORY_PROFILES "\\ALPHA\\ALPHA.RBG"), "its files are there");
    t_checkl(plib_remove(&pl, "USER", "mine"), -1, "a bad name");
    t_checkl(plib_remove(&pl, "USER", "AUX"), -1, "a DOS device");
    t_checkl(plib_remove(&pl, "USER", "NOPE"), -1, "a folder that is not there");
    t_checkl(plib_remove(&pl, "USER\\X", "MINE"), -1, "a folder with a backslash");
    t_check(dos_is_file(PROFILES "\\USER\\MINE\\MINE.RBG"), "MINE is still there");

    t_case("a folder with more than 64 files is not copied");
    make_dir(PROFILES "\\MANY\\LOTS");
    for (i = 0; i < 65; i++) {
        sprintf(path, PROFILES "\\MANY\\LOTS\\F%02d.TXT", i);
        put_text(path, "x");
    }
    t_checkl(plib_copy(&pl, "MANY", "LOTS", "USER", "LOTS2", err, sizeof err), -1, "refused");
    t_check(strstr(err, "64") != NULL && !dos_is_dir(PROFILES "\\USER\\LOTS2"), err);
    t_checkl(plib_remove(&pl, "MANY", "LOTS"), -1, "nor removed");
    t_check(dos_is_file(PROFILES "\\MANY\\LOTS\\F00.TXT"), "its files stay");

    plib_free(&pl);
    t_checkl(pl.count, 0, "plib_free empties the list");

    t_case("the limits: 256 profiles, 64 folders");
    make_dir("PRBIG\\PROG\\PROFILES\\BIGF");
    for (i = 0; i < 260; i++) {
        sprintf(path, "PRBIG\\PROG\\PROFILES\\BIGF\\P%04d", i);
        dos_make_dir(path);
        sprintf(path_b, "%s\\P%04d.RBG", path, i);
        put_text(path_b, "[PROFILE]\r\nFORMAT=1\r\n");
    }
    for (k = 1; k < 70; k++) {
        sprintf(path, "PRBIG\\PROG\\PROFILES\\F%02d", k);
        dos_make_dir(path);
    }
    log_open(BIG_LOG);
    t_checkl(plib_open(&other, "\\PRBIG\\PROG\\", NULL), 0, "open");
    log_close();
    t_checkl(other.count, PLIB_MAX, "256 are listed");
    for (i = 1; i < other.count; i++) {
        if (_fstrcmp(other.entries[i - 1].name, other.entries[i].name) >= 0 || _fstricmp(other.entries[i].folder, "BIGF") != 0) {
            t_check(0, "sorted, all in BIGF");
            break;
        }
    }
    t_checkl(other.nfolders, PLIB_MAX_FOLDERS, "64 folders are read");
    read_log(BIG_LOG);
    t_check(strstr(text, "256") != NULL && strstr(text, "full") != NULL, "the profile limit is logged");
    t_check(strstr(text, "64") != NULL && strstr(text, "folders") != NULL, "the folder limit is logged");
    plib_free(&other);
    for (i = 0; i < 260; i++) {
        sprintf(dirbuf, "PRBIG\\PROG\\PROFILES\\BIGF\\P%04d", i);
        tidy_dir(dirbuf);
    }
    for (k = 1; k < 70; k++) {
        sprintf(dirbuf, "PRBIG\\PROG\\PROFILES\\F%02d", k);
        dos_remove_dir(dirbuf);
    }
    remove(BIG_LOG);

    t_case("the origin bank: a factory profile's sounds first in the patch list, and gone again");
    make_dir(FACTORY_PROFILES "\\DELTA");
    put_text(FACTORY_PROFILES "\\DELTA\\DELTA.RBG",
             "[PROFILE]\r\nFORMAT=1\r\nORIGIN=DELTA\r\nNAME=Delta\r\nDEFAULT=LEAD\r\n[RULE]\r\nSTEP=NOTE\r\nPATCH=BASS\r\n"
             "[SOUND]\r\nPATCH=BASS\r\nNAME=Bass line\r\n[SOUND]\r\nPATCH=LEAD\r\nNAME=Lead\r\nPITCH=100\r\n");
    memset(&patch, 0, sizeof patch);
    patch.octave = 3;
    patch.v2.op[1].v[P_OL] = 63;
    patch_write(FACTORY_PROFILES "\\DELTA\\BASS.RBP", &patch);
    patch.octave = 5;
    patch.has4 = 1;
    patch.v4.conn = 2;
    patch_write(FACTORY_PROFILES "\\DELTA\\LEAD.RBP", &patch);
    profile(FACTORY_PROFILES, "BROKEN", "Broken", "ENGINE", NULL, 0);
    t_checkl(plib_open(&pl, PROG, NULL), 0, "the profiles list");
    t_checkl(lib_open(&patches, PROG, NULL), 0, "an empty patch list");
    memset(&patch, 0, sizeof patch);
    strcpy(patch.name, "BELL");
    lib_put(&patches, "FACTORY", &patch);
    strcpy(patch.name, "BRASS");
    lib_put(&patches, "FACTORY", &patch);
    strcpy(patch.name, "BELL");
    patch.has4 = 1;
    patch.octave = 5;
    lib_put(&patches, "USER", &patch);
    t_check(lib_count(&patches) == 3 && patches.factory == 2 && patches.user == 1 && patches.banks == 0, "FACTORY BELL and BRASS, USER BELL");
    for (i = 0; i < 3; i++) {
        _fmemcpy(&before[i], lib_entry(&patches, i), sizeof before[i]);
        lib_path(&patches, i, before_path[i], sizeof before_path[i]);
    }
    cap = patches.cap;
    log_open(ORIGIN_LOG);

    t_checkl(origin_add(&patches, &pl, "DELTA"), 0, "added");
    t_check(lib_count(&patches) == 5 && lib_origin_count(&patches) == 2, "two entries first, three after");
    t_check(patches.factory == 2 && patches.user == 1 && patches.banks == 0 && patches.files == 0, "the library's counts do not change");
    t_check(entry_is(&patches, 0, "*ORIGIN*", "BASS") && entry_is(&patches, 1, "*ORIGIN*", "LEAD"), "in the profile's screen order, in a folder no real one can be");
    t_check(!name_valid(LIB_ORIGIN_FOLDER) && !folder_valid(LIB_ORIGIN_FOLDER), "a name no folder can have");
    t_check(lib_entry(&patches, 0)->has4 == 0 && lib_entry(&patches, 0)->octave == 3, "BASS: 2-op, octave 3, from its file");
    t_check(lib_entry(&patches, 1)->has4 == 1 && lib_entry(&patches, 1)->octave == 5, "LEAD: 4-op, octave 5");
    lib_origin_name(&patches, 0, label);
    t_check(strcmp(label, "Bass line") == 0, label);
    lib_origin_name(&patches, 1, label);
    t_check(strcmp(label, "Lead") == 0, label);
    lib_origin_name(&patches, 2, label);
    t_check(label[0] == '\0', "no sound name past the bank");
    lib_bank_label(&patches, 0, label);
    t_check(strcmp(label, "DELTA (FACTORY)") == 0, label);
    lib_bank_label(&patches, 2, label);
    t_check(strcmp(label, "FACTORY") == 0, "another bank is named by its folder");
    lib_bank(&patches, 1, &first, &count);
    t_check(first == 0 && count == 2, "a bank of its own");
    lib_bank(&patches, 4, &first, &count);
    t_check(first == 4 && count == 1, "USER after it");
    t_check(entry_is(&patches, 2, "FACTORY", "BELL") && entry_is(&patches, 3, "FACTORY", "BRASS") && entry_is(&patches, 4, "USER", "BELL"), "the rest in order");
    t_checkl(lib_find(&patches, "FACTORY\\BELL"), 2, "lookup finds the moved entry");
    t_checkl(lib_find(&patches, "BRASS"), 3, "a bare name is still FACTORY's");
    t_check(lib_find(&patches, "BASS") < 0 && lib_find(&patches, "DELTA\\BASS") < 0, "a bare name and its profile's name are not the bank's");
    t_checkl(lib_path(&patches, 0, path, sizeof path), 0, "BASS's path");
    t_check(strcmp(path, "\\PRLTREE\\PROG\\FACTORY\\PROFILES\\DELTA\\BASS.RBP") == 0, path);
    t_checkl(lib_path(&patches, 1, path, sizeof path), 0, "LEAD's path");
    t_check(strcmp(path, "\\PRLTREE\\PROG\\FACTORY\\PROFILES\\DELTA\\LEAD.RBP") == 0, path);
    t_checkl(patch_read(path, &patch, err, sizeof err), 0, err);
    t_check(patch.has4 == 1 && patch.octave == 5, "which is the file the row describes");
    t_checkl(lib_path(&patches, 0, path, 12), -1, "a short buffer");
    t_checkl(lib_path(&patches, 2, path, sizeof path), 0, "FACTORY's own path");
    t_check(strcmp(path, before_path[0]) == 0, path);
    t_checkl(lib_path(&patches, 4, path, sizeof path), 0, "USER's");
    t_check(strcmp(path, before_path[2]) == 0, path);
    t_checkl(lib_path(&patches, 5, path, sizeof path), -1, "past the end");
    t_checkl(origin_add(&patches, &pl, "DELTA"), -1, "a second bank is refused");
    t_checkl(lib_count(&patches), 5, "and changes nothing");

    lib_origin_drop(&patches);
    t_check(lib_count(&patches) == 3 && lib_origin_count(&patches) == 0 && patches.origin == NULL, "dropped: the three entries are back");
    t_check(patches.factory == 2 && patches.user == 1 && patches.banks == 0 && patches.cap == cap, "counts and room as before");
    ok = 1;
    for (i = 0; i < 3; i++) {
        lib_path(&patches, i, path, sizeof path);
        if (_fmemcmp(lib_entry(&patches, i), &before[i], sizeof before[i]) != 0 || strcmp(path, before_path[i]) != 0) ok = 0;
    }
    t_check(ok, "each entry and its path are as they were");
    lib_origin_drop(&patches);
    t_checkl(lib_count(&patches), 3, "dropping again does nothing");

    t_check(origin_add(&patches, &pl, "") < 0 && origin_add(&patches, &pl, "NOSUCH") < 0 && origin_add(&patches, &pl, "BROKEN") < 0 &&
            origin_add(&patches, &pl, "delta") < 0 && origin_add(&patches, &pl, "CON") < 0 && origin_add(&patches, &pl, "..\\X") < 0 &&
            origin_add(&patches, &pl, "DELTA2XX9") < 0 && origin_add(&patches, &pl, "12") < 0,
            "none, a missing profile, one that does not read, a lower-case name, a DOS device, a path, a long name, digits only");
    t_check(lib_count(&patches) == 3 && patches.origin == NULL, "each leaves the list as it was");
    log_close();
    read_log(ORIGIN_LOG);
    t_check(strstr(text, "FACTORY\\NOSUCH") != NULL && strstr(text, "FACTORY\\BROKEN") != NULL && strstr(text, "skipped") != NULL,
            "the reason of a profile that does not read is logged");
    remove(ORIGIN_LOG);

    t_case("the origin bank: no room, no list, and lib_free");
    memset(&full, 0, sizeof full);
    full.entries = (Entry __far *)_fmalloc(sizeof(Entry) * LIB_MAX);
    t_check(full.entries != NULL, "memory for 2,048 entries");
    if (full.entries != NULL) {
        full.cap = LIB_MAX;
        full.count = LIB_MAX - 1;
        _fmemset(full.entries, 0, sizeof(Entry) * LIB_MAX);
        t_checkl(origin_add(&full, &pl, "DELTA"), -1, "two more would pass LIB_MAX");
        t_check(full.count == LIB_MAX - 1 && full.origin == NULL, "the list is as it was");
        full.count = LIB_MAX - 2;
        t_checkl(origin_add(&full, &pl, "DELTA"), 0, "exactly LIB_MAX fits");
        t_checkl(lib_count(&full), LIB_MAX, "a full list");
        lib_free(&full);
        t_check(full.origin == NULL && full.entries == NULL, "lib_free releases the bank with the list");
    }
    memset(&full, 0, sizeof full);
    t_checkl(origin_add(&full, &pl, "DELTA"), -1, "a library that was never opened takes none");
    t_checkl(lib_origin_add(&patches, "D", "L", NULL, 0), -1, "no rows");
    t_checkl(lib_origin_add(&patches, "D", "L", NULL, LIB_ORIGIN_MAX + 1), -1, "too many rows");
    lib_free(&patches);
    plib_free(&pl);

    for (i = made_count - 1; i >= 0; i--) {
        _fstrcpy(dirbuf, made[i]);
        tidy_dir(dirbuf);
    }
    remove(LOG_PATH);
    _ffree(made);

    return t_done();
}
