/* The Profile screen's logic over a tree built on the DOSBox-X C: at run time (a factory-like profile and the player's own,
   with a taken name, a profile at the 4,096-byte limit, and other folders). Moving between fields and sounds, typing on
   Folder, Name and Title (never the piano), Folder's choices, taking a patch, the marks and the count, every save (in
   place, copy, move, ReBeep's own as a copy, the replace warning in both flows, a new folder, the list read again), each
   refusal, a failed write that keeps the old files, leaving with Save, Discard and Cancel, the prompts' lines and keys
   (names at their limit too, drawn inside the window), the Ctrl+E gate (ReBeep's profile, the player's with another sound or a
   field unsaved, the sound itself carried in, and a Cancel, refusal or failed save dropping the edit), a held Space, the help,
   and every Profiles and Profile binding documented by its help table. The factory files are checked byte for byte after the
   writing cases. */
#include <dos.h>
#include <malloc.h>
#include <stdio.h>
#include <string.h>

#include "testlib.h"
#include "../../src/studio/dos.h"
#include "../../src/studio/kbd.h"
#include "../../src/studio/keys.h"
#include "../../src/studio/library.h"
#include "../../src/studio/log.h"
#include "../../src/studio/origin.h"
#include "../../src/studio/patch.h"
#include "../../src/studio/profed.h"
#include "../../src/studio/profile.h"
#include "../../src/studio/proflib.h"
#include "../../src/studio/roles.h"
#include "../../src/studio/screens.h"
#include "../../src/studio/video.h"

#define TREE "PEDTREE"
#define PROG "\\PEDTREE\\PROG\\"
#define ROOT "PEDTREE\\PROG\\"
#define FPROF ROOT "FACTORY\\PROFILES"
#define PROFS ROOT "PROFILES"
#define GPC_DIR FPROF "\\GPC"
#define USER_DIR PROFS "\\USER"
#define BIG_BYTES 4096

#define SC_ESC 0x01
#define SC_1 0x02
#define SC_BACK 0x0E
#define SC_TAB 0x0F
#define SC_E 0x12
#define SC_ENTER 0x1C
#define SC_CTRL 0x1D
#define SC_S 0x1F
#define SC_D 0x20
#define SC_SHIFT 0x2A
#define SC_Z 0x2C
#define SC_C 0x2E
#define SC_M 0x32
#define SC_SPACE 0x39
#define SC_F1 0x3B
#define SC_F2 0x3C
#define SC_UP (0x48 | KBD_EXT)
#define SC_DOWN (0x50 | KBD_EXT)
#define SC_LEFT (0x4B | KBD_EXT)
#define SC_RIGHT (0x4D | KBD_EXT)

typedef struct { char names[24][13]; int n; } Names;

static ProfEd pe;
static ProfLib pl;
static Profile chk;
static Patch patch;
static Patch chosen;
static Patch own;     /* a sound's patch as its file holds it */
static Patch got;
static Library lib;   /* the patch list's library, for the origin bank */
static Names files;
static char err[120];
static char text[BIG_BYTES + 200];
static char path[120];
static char path_b[120];
static char listing[200];
static char snap_rbg[800];
static char snap_eng[PATCH_FILE_MAX + 1];
static char snap_sq[PATCH_FILE_MAX + 1];
static long snap_rbg_n, snap_eng_n, snap_sq_n;
static char now[PATCH_FILE_MAX + 1];
static const char *origin_line = "";   /* the [PROFILE] line profile() adds after FORMAT=1: "" or "ORIGIN=GPC\r\n" */

static void add_name(const char *name, void *arg)
{
    Names *l = (Names *)arg;

    if (l->n < 24) strcpy(l->names[l->n++], name);
}

/* Removes `dir` and everything under it; `dir` has room for one more component. */
static void wipe(char *dir)
{
    Names subs;
    size_t len = strlen(dir);
    int i;

    files.n = 0;
    subs.n = 0;
    strcpy(dir + len, "\\*.*");
    dos_each(dir, 0, add_name, &files);
    for (i = 0; i < files.n; i++) {
        sprintf(path_b, "%.*s\\%s", (int)len, dir, files.names[i]);
        _dos_setfileattr(path_b, _A_NORMAL);
        remove(path_b);
    }
    dos_each(dir, 1, add_name, &subs);
    dir[len] = '\0';
    for (i = 0; i < subs.n; i++) {
        sprintf(dir + len, "\\%s", subs.names[i]);
        wipe(dir);
        dir[len] = '\0';
    }
    dos_remove_dir(dir);
}

static void wipe_tree(const char *dir)
{
    static char buf[100];

    strcpy(buf, dir);
    if (dos_is_dir(buf)) wipe(buf);
}

static void put_text(const char *file, const char *body)
{
    FILE *f = fopen(file, "wb");

    if (f != NULL) {
        fputs(body, f);
        fclose(f);
    }
}

static void put_patch(const char *file, int ar)
{
    memset(&patch, 0, sizeof patch);
    patch.octave = 4;
    patch.v2.op[0].v[P_AR] = (unsigned char)ar;
    patch.v2.op[1].v[P_OL] = 63;
    patch_write(file, &patch);
}

/* A profile folder <dir>\<name> playing ENGINE (and SQUEAL when `two`), each with a [SOUND], titled `title`. */
static void profile(const char *dir, const char *name, const char *title, int two, int ar)
{
    sprintf(path, "%s\\%s", dir, name);
    dos_make_dir(path);
    sprintf(path, "%s\\%s\\ENGINE.RBP", dir, name);
    put_patch(path, ar);
    if (two) {
        sprintf(path, "%s\\%s\\SQUEAL.RBP", dir, name);
        put_patch(path, 5);
    }
    sprintf(text, "[PROFILE]\r\nFORMAT=1\r\n%sNAME=%s\r\nDEFAULT=ENGINE\r\n", origin_line, title);
    if (two) strcat(text, "[RULE]\r\nSTEP=NOTE\r\nPATCH=SQUEAL\r\n");
    strcat(text, "[SOUND]\r\nPATCH=ENGINE\r\nNAME=Engine\r\nDESCRIPTION=The whole race\r\n");
    if (two) strcat(text, "[SOUND]\r\nPATCH=SQUEAL\r\nNAME=Squeal\r\nPITCH=1000\r\n");
    sprintf(path, "%s\\%s\\%s.RBG", dir, name, name);
    put_text(path, text);
}

/* A profile at exactly 4,096 bytes: a Title one character longer would pass the limit. */
static void big_profile(void)
{
    char filler[65];
    int left;
    size_t n;

    dos_make_dir(USER_DIR "\\BIG");
    put_patch(USER_DIR "\\BIG\\ENGINE.RBP", 7);
    strcpy(text, "[PROFILE]\r\nFORMAT=1\r\nNAME=Big\r\nDEFAULT=ENGINE\r\n");
    memset(filler, 'x', 62);
    filler[0] = ';';
    filler[1] = ' ';
    strcpy(filler + 62, "\r\n");
    left = BIG_BYTES - (int)strlen(text);
    while (left > 67) {
        strcat(text, filler);
        left -= 64;
    }
    n = strlen(text);
    text[n] = ';';
    text[n + 1] = ' ';
    memset(text + n + 2, 'x', (size_t)(left - 4));
    strcpy(text + n + 2 + (size_t)(left - 4), "\r\n");
    put_text(USER_DIR "\\BIG\\BIG.RBG", text);
}

static void build_profiles(void)
{
    profile(USER_DIR, "GPC2", "Grand Prix, loud engine", 1, 12);
    put_text(USER_DIR "\\GPC2\\EXTRA.TXT", "kept");
    profile(USER_DIR, "TAKEN", "Taken", 0, 3);
    put_text(USER_DIR "\\TAKEN\\OLD.TXT", "the earlier copy");
    big_profile();
    profile(PROFS "\\GAMES", "GAME1", "Game one", 0, 4);
    dos_make_dir(PROFS "\\EMPTY");
}

/* The profiles tree as it starts each case (the factory folder is built once and only ever checked). */
static void fresh(void)
{
    wipe_tree(PROFS);
    build_profiles();
}

static int disk(const char *file, char *dst, unsigned max)
{
    return (int)dos_read_file(file, dst, max);
}

/* 1 when ReBeep's own GPC is byte for byte as built, and holds no other file. */
static int factory_ok(void)
{
    long n;

    n = dos_read_file(GPC_DIR "\\GPC.RBG", now, sizeof now);
    if (n < 0 || n != snap_rbg_n || memcmp(now, snap_rbg, (size_t)n) != 0) return 0;
    n = dos_read_file(GPC_DIR "\\ENGINE.RBP", now, sizeof now);
    if (n < 0 || n != snap_eng_n || memcmp(now, snap_eng, (size_t)n) != 0) return 0;
    n = dos_read_file(GPC_DIR "\\SQUEAL.RBP", now, sizeof now);
    if (n < 0 || n != snap_sq_n || memcmp(now, snap_sq, (size_t)n) != 0) return 0;
    files.n = 0;
    dos_each(GPC_DIR "\\*.*", 0, add_name, &files);
    return files.n == 3;
}

static const char *files_in(const char *dir)
{
    char held[13];
    int i;
    int j;

    files.n = 0;
    sprintf(path, "%s\\*.*", dir);
    dos_each(path, 0, add_name, &files);
    for (i = 1; i < files.n; i++) {
        strcpy(held, files.names[i]);
        for (j = i - 1; j >= 0 && strcmp(files.names[j], held) > 0; j--) strcpy(files.names[j + 1], files.names[j]);
        strcpy(files.names[j + 1], held);
    }
    listing[0] = '\0';
    for (i = 0; i < files.n; i++) sprintf(listing + strlen(listing), i == 0 ? "%s" : " %s", files.names[i]);
    return listing;
}

static void reread(void)
{
    plib_open(&pl, PROG, NULL);
}

static int open_at(const char *folder, const char *name)
{
    reread();
    return profed_open(&pe, &pl, plib_find(&pl, folder, name), err, sizeof err);
}

/* A key down and up: the PA_* the make returned. */
static int press(unsigned scan)
{
    int r = profed_event(&pe, scan);

    profed_event(&pe, scan | KBD_BREAK);
    return r;
}

static int press_with(unsigned mod, unsigned scan)
{
    int r;

    profed_event(&pe, mod);
    r = press(scan);
    profed_event(&pe, mod | KBD_BREAK);
    return r;
}

/* What the screen loop does with an action: performs it, and reads the profiles again at once after a save. */
static int perform(int act)
{
    int r = 0;

    if (act == PA_BACK || act == PA_SAVE || act == PA_EDIT || act == PA_HELP || act >= PA_PICK) {
        r = profed_act(&pe, &pl, act, err, sizeof err);
        if (pe.relist) reread();
    }
    return r;
}

/* Ctrl+E: what the gate answers (PA_EDIT: the editor opens now, 0: a prompt came up or nothing happened). */
static int edit(void)
{
    return perform(press_with(SC_CTRL, SC_E));
}

/* A key through the event and the action it returned. */
static int go(unsigned scan)
{
    return perform(press(scan));
}

static int save(void)
{
    return perform(press_with(SC_CTRL, SC_S));
}

static void type_one(char c)
{
    unsigned shift;
    unsigned scan;

    for (shift = 0; shift < 2; shift++) {
        for (scan = 2; scan < 0x3A; scan++) {
            if (key_text_char(scan, shift ? MOD_SHIFT : 0) != c) continue;
            if (shift) profed_event(&pe, SC_SHIFT);
            press(scan);
            if (shift) profed_event(&pe, SC_SHIFT | KBD_BREAK);
            return;
        }
    }
}

static void type(const char *s)
{
    for (; *s != '\0'; s++) type_one(*s);
}

static void clear_field(void)
{
    int i;

    for (i = 0; i < 30; i++) press(SC_BACK);
}

static void focus_on(int focus)
{
    pe.focus = focus;
}

/* Folder, Name or Title: the text the field holds (the new Folder's own text on a new one). */
static int says(int i, char mark, const char *label, const char *value)
{
    return i < pe.nsay && pe.say[i].mark == mark && strcmp(pe.say[i].label, label) == 0 && strcmp(pe.say[i].value, value) == 0;
}

static int load_disk(const char *folder, const char *name)
{
    reread();
    if (plib_dir(&pl, folder, name, path, sizeof path) != 0) return -1;
    return prof_load(&chk, path, folder, name, err, sizeof err);
}

static int voice_is(int n, const Patch *want)
{
    _fmemcpy(&got, &chk.sound[n].voice, sizeof got);
    return patch_equal(&got, want);
}

/* Sound `n` as the screen holds it, not as the disk does. */
static int voice_held(int n, const Patch *want)
{
    _fmemcpy(&got, &pe.pr.sound[n].voice, sizeof got);
    return patch_equal(&got, want);
}

static int has(const char *needle)
{
    return strstr(pe.msg, needle) != NULL;
}

static int glyph_at(int x, int y)
{
    return (int)(scr_cell(x, y) & 0xFF);
}

/* The column where the text `s` starts on row `y` of the screen, or -1. */
static int find_on_row(int y, const char *s)
{
    int n = (int)strlen(s);
    int x;
    int k;

    for (x = 0; x + n <= VIDEO_COLS; x++) {
        for (k = 0; k < n && glyph_at(x + k, y) == (unsigned char)s[k]; k++) {
        }
        if (k == n) return x;
    }
    return -1;
}

/* The column of the last single-line vertical bar on row `y` (a window's right frame), or -1. */
static int last_bar(int y)
{
    int x;

    for (x = VIDEO_COLS - 1; x >= 0 && glyph_at(x, y) != 0xB3; x--) {
    }
    return x;
}

/* A refused Ctrl+S: nothing opens, nothing is written, the reason is in the warning colour. */
static int refused(const char *word)
{
    int r = save();

    return r == 0 && pe.prompt == PP_NONE && pe.msgRole == R_WARNING && has(word) && pe.saved == 0;
}

static int documented(const HelpRow *rows, int count, int id)
{
    int i;
    int j;

    for (i = 0; i < count; i++) {
        if (rows[i].ids == NULL) continue;
        for (j = 0; rows[i].ids[j] != 0; j++) {
            if (rows[i].ids[j] == id) return 1;
        }
    }
    return 0;
}

int main(void)
{
    int i;
    int r;

    wipe_tree(TREE);
    dos_make_dir(TREE);
    dos_make_dir(TREE "\\PROG");
    dos_make_dir(ROOT "FACTORY");
    dos_make_dir(FPROF);
    origin_line = "ORIGIN=GPC\r\n";
    profile(FPROF, "GPC", "Grand Prix Circuit", 1, 9);
    origin_line = "";
    snap_rbg_n = dos_read_file(GPC_DIR "\\GPC.RBG", snap_rbg, sizeof snap_rbg);
    snap_eng_n = dos_read_file(GPC_DIR "\\ENGINE.RBP", snap_eng, sizeof snap_eng);
    snap_sq_n = dos_read_file(GPC_DIR "\\SQUEAL.RBP", snap_sq, sizeof snap_sq);
    dos_make_dir(PROFS);
    dos_make_dir(USER_DIR);
    log_open("PEDTREE.LOG");
    prof_init(&chk);
    memset(&chosen, 0, sizeof chosen);
    strcpy(chosen.name, "CHOSEN");
    chosen.octave = 5;
    chosen.v2.conn = 1;
    chosen.v2.op[0].v[P_AR] = 15;
    chosen.v2.op[0].v[P_MULT] = 3;
    chosen.v2.op[1].v[P_OL] = 20;
    chosen.has4 = 1;
    chosen.v4 = chosen.v2;
    chosen.v4.fb = 3;
    chosen.v4.op[2].v[P_AR] = 11;

    t_case("typed characters: the US layout, Shift, and what is left to the piano");
    t_check(key_text_char(0x1E, 0) == 'a' && key_text_char(0x1E, MOD_SHIFT) == 'A', "a letter in the case typed");
    t_check(key_text_char(SC_1, 0) == '1' && key_text_char(SC_1, MOD_SHIFT) == '!', "a digit and its symbol");
    t_check(key_text_char(0x0C, 0) == '-' && key_text_char(0x0C, MOD_SHIFT) == '_' && key_text_char(0x0D, MOD_SHIFT) == '+', "- _ +");
    t_check(key_text_char(0x27, 0) == ';' && key_text_char(0x27, MOD_SHIFT) == ':' && key_text_char(0x28, MOD_SHIFT) == '"' &&
            key_text_char(0x29, MOD_SHIFT) == '~' && key_text_char(0x2B, 0) == '\\' && key_text_char(0x2B, MOD_SHIFT) == '|', "punctuation");
    t_check(key_text_char(0x33, 0) == ',' && key_text_char(0x34, 0) == '.' && key_text_char(0x35, 0) == '/' &&
            key_text_char(0x35, MOD_SHIFT) == '?' && key_text_char(0x1A, MOD_SHIFT) == '{' && key_text_char(0x1B, 0) == ']', "the rest");
    t_check(key_text_char(SC_SPACE, 0) == ' ', "Space");
    t_check(key_text_char(0x1E, MOD_CTRL) == 0 && key_text_char(0x1E, MOD_ALT) == 0 && key_text_char(0x1E | KBD_BREAK, 0) == 0 &&
            key_text_char(0x1E | KBD_EXT, 0) == 0, "not with Ctrl or Alt, a break or an E0 key");
    t_check(key_text_char(SC_ESC, 0) == 0 && key_text_char(SC_ENTER, 0) == 0 && key_text_char(SC_BACK, 0) == 0 &&
            key_text_char(SC_F1, 0) == 0 && key_text_char(SC_SHIFT, 0) == 0 && key_text_char(0x7F, 0) == 0, "no control or function key");
    for (i = 0x20; i < 0x7F; i++) {
        unsigned scan;
        int found = 0;

        for (scan = 0; scan < 0x3A && !found; scan++) {
            found = key_text_char(scan, 0) == i || key_text_char(scan, MOD_SHIFT) == i;
        }
        if (!found) {
            sprintf(listing, "ASCII %02X can be typed", i);
            t_check(0, listing);
            break;
        }
    }

    t_case("opening: ReBeep's own, the player's own, another folder");
    fresh();
    t_checkl(open_at("FACTORY", "GPC"), 0, err);
    t_check(pe.factory == 1 && strcmp(pe.from_folder, "FACTORY") == 0 && strcmp(pe.from_name, "GPC") == 0 &&
            strcmp(pe.pr.title, "Grand Prix Circuit") == 0 && pe.pr.nsounds == 2, "the profile as read");
    t_check(pe.focus == PF_SOUNDS && !profed_typing(&pe) && pe.changed == 0 && profed_unsaved(&pe) == 0 && pe.prompt == PP_NONE &&
            pe.help == 0 && pe.msg[0] == '\0', "the first sound has the focus and nothing is marked");
    profed_load_line(&pe, listing, sizeof listing);
    t_check(strcmp(listing, "REBEEP /G:GPC") == 0, listing);
    t_checkl(open_at("USER", "GPC2"), 0, err);
    t_check(pe.factory == 0 && pe.folder_pick == 0 && strcmp(pe.pr.folder, "USER") == 0, "USER is Folder's first choice");
    profed_load_line(&pe, listing, sizeof listing);
    t_check(strcmp(listing, "REBEEP /G:USER\\GPC2") == 0, listing);
    t_checkl(open_at("GAMES", "GAME1"), 0, err);
    t_check(pe.folder_pick == 2 && strcmp(pe.pr.folder, "GAMES") == 0, "another folder is its place among the folders");
    profed_load_line(&pe, listing, 8);
    t_check(strcmp(listing, "REBEEP ") == 0, "a short buffer is cut and ended");
    t_checkl(profed_open(&pe, &pl, 99, err, sizeof err), -1, "no such entry");
    t_check(err[0] != '\0', "with a reason");

    t_case("Up and Down: Folder, Name, Title, the sounds");
    open_at("USER", "GPC2");
    t_check(go(SC_UP) == 0 && pe.focus == PF_TITLE && profed_typing(&pe), "Up from the first sound is Title");
    go(SC_UP);
    t_checkl(pe.focus, PF_NAME, "Name");
    go(SC_UP);
    t_checkl(pe.focus, PF_FOLDER, "Folder");
    go(SC_UP);
    t_checkl(pe.focus, PF_FOLDER, "and it stops there");
    for (i = 0; i < 3; i++) go(SC_DOWN);
    t_check(pe.focus == PF_SOUNDS && !profed_typing(&pe), "Down is the first sound");
    go(SC_DOWN);
    t_checkl(pe.focus, PF_SOUNDS + 1, "the second");
    go(SC_DOWN);
    t_checkl(pe.focus, PF_SOUNDS + 1, "and it stops at the last");
    t_check(pe.changed == 0 && profed_unsaved(&pe) == 0, "moving marks nothing");

    t_case("the keys on a sound");
    focus_on(PF_SOUNDS);
    t_checkl(press(SC_ENTER), PA_CHOOSE, "Enter chooses");
    t_checkl(press(SC_SPACE), PA_PLAY, "Space plays");
    t_checkl(press_with(SC_CTRL, SC_E), PA_EDIT, "Ctrl+E edits");
    t_checkl(press_with(SC_CTRL, SC_S), PA_SAVE, "Ctrl+S saves");
    t_checkl(press(SC_ESC), PA_BACK, "Esc leaves");
    t_checkl(press(SC_F1), PA_HELP, "F1 is help");
    t_checkl(press(SC_LEFT), PA_NONE, "Left does nothing on a sound");
    t_check(pe.mods == 0 && pe.changed == 0, "no modifier is left held, nothing changed");
    t_checkl(press(SC_Z), PA_NONE, "a piano key is no action");
    t_check(!profed_typing(&pe) && pe.changed == 0 && strcmp(pe.pr.name, "GPC2") == 0, "and edits nothing: the screen loop plays it");
    profed_event(&pe, SC_CTRL);
    t_check((pe.mods & MOD_CTRL) != 0, "Ctrl held is in mods, for the loop's piano check");
    profed_event(&pe, SC_CTRL | KBD_BREAK);
    t_check(pe.mods == 0, "and released");

    t_case("holding Space plays the sound once; held keys on a field still repeat");
    focus_on(PF_SOUNDS);
    t_checkl(profed_event(&pe, SC_SPACE), PA_PLAY, "the make plays");
    t_checkl(profed_event(&pe, SC_SPACE), PA_NONE, "a typematic repeat does not");
    t_checkl(profed_event(&pe, SC_SPACE), PA_NONE, "nor the next one");
    profed_event(&pe, SC_SPACE | KBD_BREAK);
    t_checkl(profed_event(&pe, SC_SPACE), PA_PLAY, "Space pressed again after the release plays");
    profed_event(&pe, SC_SPACE | KBD_BREAK);
    focus_on(PF_TITLE);
    r = (int)strlen(pe.pr.title);
    profed_event(&pe, SC_BACK);
    profed_event(&pe, SC_BACK);
    profed_event(&pe, SC_BACK);
    profed_event(&pe, SC_BACK | KBD_BREAK);
    t_checkl((int)strlen(pe.pr.title), r - 3, "a held Backspace goes on deleting");

    t_case("the keys on a field: typing wins, the piano and Space stay quiet");
    open_at("USER", "GPC2");
    focus_on(PF_NAME);
    t_check(profed_typing(&pe), "a field is typing");
    t_checkl(press(SC_ENTER), PA_NONE, "Enter does nothing on Name");
    t_checkl(press_with(SC_CTRL, SC_E), PA_NONE, "Ctrl+E does nothing with no sound selected");
    t_checkl(press(SC_SPACE), PA_NONE, "Space on Name is no play");
    t_check(strcmp(pe.pr.name, "GPC2") == 0 && pe.changed == 0, "and no space either");
    t_checkl(press(SC_Z), PA_NONE, "a piano key on Name types its letter");
    t_check(strcmp(pe.pr.name, "GPC2Z") == 0 && (pe.changed & PFC_NAME), "Z");
    t_checkl(press_with(SC_CTRL, SC_S), PA_SAVE, "Ctrl+S saves from a field");
    t_checkl(press(SC_ESC), PA_BACK, "Esc leaves from a field");
    t_checkl(press(SC_F1), PA_HELP, "F1 is help from a field");
    focus_on(PF_FOLDER);
    t_checkl(press(SC_SPACE), PA_NONE, "Space on Folder");
    t_checkl(press(SC_Z), PA_NONE, "and a letter on a listed folder do nothing");
    t_check(strcmp(pe.pr.folder, "USER") == 0 && strcmp(pe.newfolder, "") == 0 && !(pe.changed & PFC_FOLDER), "Folder is as it was");
    focus_on(PF_TITLE);
    r = (int)strlen(pe.pr.title);
    t_checkl(press(SC_SPACE), PA_NONE, "Space on Title");
    t_check((int)strlen(pe.pr.title) == r + 1 && pe.pr.title[r] == ' ', "types a space");
    t_check(!(pe.changed & PFC_TITLE), "a space at the end is no change");
    press(SC_Z);
    t_checkl((long)strlen(pe.pr.title), 24, "Title holds 24 characters");
    t_check(pe.pr.title[r] == ' ', "the full title refuses another");
    t_checkl(press(SC_ENTER), PA_NONE, "Enter does nothing on Title");

    t_case("typing Name: upper case, digits, - and _, Backspace, eight at most, the mark");
    open_at("USER", "GPC2");
    focus_on(PF_NAME);
    clear_field();
    t_check(pe.pr.name[0] == '\0' && (pe.changed & PFC_NAME), "emptied: changed");
    type("my-game_1");
    t_check(strcmp(pe.pr.name, "MY-GAME_") == 0, pe.pr.name);
    press(SC_BACK);
    t_check(strcmp(pe.pr.name, "MY-GAME") == 0, "Backspace");
    press(0x32 | KBD_EXT);
    t_check(strcmp(pe.pr.name, "MY-GAME") == 0, "an E0 key types nothing");
    profed_event(&pe, SC_CTRL);
    press(0x1E);
    profed_event(&pe, SC_CTRL | KBD_BREAK);
    t_check(strcmp(pe.pr.name, "MY-GAME") == 0, "nor does Ctrl+A");
    clear_field();
    type("GPC2");
    t_check(strcmp(pe.pr.name, "GPC2") == 0 && pe.changed == 0 && profed_unsaved(&pe) == 0, "typed back, the mark clears");

    t_case("typing Title: any printable character in the case typed");
    open_at("USER", "GPC2");
    focus_on(PF_TITLE);
    clear_field();
    t_check(pe.pr.title[0] == '\0' && (pe.changed & PFC_TITLE), "emptied");
    type("Hello, World! [a-z] {A_Z} 1+2=3 ~|");
    t_check(strcmp(pe.pr.title, "Hello, World! [a-z] {A_Z") == 0, pe.pr.title);
    clear_field();
    type("Mix: A'b\"c");
    t_check(strcmp(pe.pr.title, "Mix: A'b\"c") == 0, pe.pr.title);
    clear_field();
    type("Grand Prix, loud engine");
    t_check(pe.changed == 0, "typed back, the mark clears");

    t_case("Folder: Left and Right through USER, the folders and a new one, never FACTORY");
    open_at("USER", "GPC2");
    focus_on(PF_FOLDER);
    press(SC_RIGHT);
    t_check(pe.folder_pick == 1 && strcmp(pe.pr.folder, "EMPTY") == 0 && (pe.changed & PFC_FOLDER), "the first folder, marked");
    press(SC_RIGHT);
    t_check(pe.folder_pick == 2 && strcmp(pe.pr.folder, "GAMES") == 0, "the next");
    press(SC_RIGHT);
    t_check(pe.folder_pick == 3 && pe.pr.folder[0] == '\0', "then a new folder, empty");
    type("abc");
    t_check(strcmp(pe.newfolder, "ABC") == 0 && strcmp(pe.pr.folder, "ABC") == 0 && (pe.changed & PFC_FOLDER), "typed on Folder");
    press(SC_BACK);
    t_check(strcmp(pe.pr.folder, "AB") == 0, "Backspace");
    press(SC_RIGHT);
    t_check(pe.folder_pick == 0 && strcmp(pe.pr.folder, "USER") == 0 && pe.changed == 0, "wraps to USER, no mark");
    press(SC_LEFT);
    t_check(pe.folder_pick == 3 && strcmp(pe.pr.folder, "AB") == 0, "Left wraps to the new one, which kept its name");
    press(SC_LEFT);
    t_check(strcmp(pe.pr.folder, "GAMES") == 0, "Left");
    for (i = 0; i < 8; i++) {
        press(SC_RIGHT);
        if (strcmp(pe.pr.folder, "FACTORY") == 0) break;
    }
    t_check(strcmp(pe.pr.folder, "FACTORY") != 0, "FACTORY is never a choice");
    open_at("GAMES", "GAME1");
    focus_on(PF_FOLDER);
    press(SC_LEFT);
    t_check(strcmp(pe.pr.folder, "EMPTY") == 0, "a profile in another folder starts there");

    t_case("ReBeep's profile: a change of any kind moves Folder from FACTORY to USER");
    open_at("FACTORY", "GPC");
    focus_on(PF_FOLDER);
    t_check(strcmp(pe.pr.folder, "FACTORY") == 0, "Folder shows FACTORY at first");
    press(SC_RIGHT);
    t_check(strcmp(pe.pr.folder, "USER") == 0 && pe.changed == PFC_FOLDER && profed_unsaved(&pe) == 1, "Right lands on USER, marked");
    open_at("FACTORY", "GPC");
    focus_on(PF_FOLDER);
    press(SC_LEFT);
    t_check(pe.folder_pick == 3 && pe.pr.folder[0] == '\0' && pe.changed == PFC_FOLDER, "Left is the new folder");
    open_at("FACTORY", "GPC");
    focus_on(PF_NAME);
    press(SC_BACK);
    t_check(strcmp(pe.pr.folder, "USER") == 0 && pe.changed == (PFC_FOLDER | PFC_NAME) && profed_unsaved(&pe) == 2, "typing Name");
    open_at("FACTORY", "GPC");
    focus_on(PF_TITLE);
    press(SC_BACK);
    t_check(strcmp(pe.pr.folder, "USER") == 0 && pe.changed == (PFC_FOLDER | PFC_TITLE), "typing Title");
    open_at("FACTORY", "GPC");
    focus_on(PF_NAME);
    press(SC_Z);
    press(SC_BACK);
    t_check(strcmp(pe.pr.folder, "USER") == 0 && pe.changed == PFC_FOLDER, "Name typed back: Folder stays USER and marked");
    open_at("FACTORY", "GPC");
    focus_on(PF_NAME);
    press(SC_ENTER);
    press(SC_SPACE);
    t_check(strcmp(pe.pr.folder, "FACTORY") == 0 && pe.changed == 0, "a key that changes nothing is no change");
    open_at("FACTORY", "GPC");
    profed_take(&pe, 1, &chosen);
    t_check(strcmp(pe.pr.folder, "USER") == 0 && pe.changed == PFC_FOLDER && profed_unsaved(&pe) == 2, "taking a patch");
    t_check(factory_ok(), "the factory files are as they were");

    t_case("ReBeep's profile: FACTORY stays a choice while only Folder differs, and returns once a change is undone");
    open_at("FACTORY", "GPC");
    focus_on(PF_FOLDER);
    t_check(pe.folder_pick == PICK_FACTORY, "opens on FACTORY");
    press(SC_RIGHT);
    t_check(strcmp(pe.pr.folder, "USER") == 0 && pe.changed == PFC_FOLDER, "Right is USER");
    press(SC_LEFT);
    t_check(strcmp(pe.pr.folder, "FACTORY") == 0 && pe.changed == 0 && profed_unsaved(&pe) == 0, "Left is FACTORY again, nothing marked");
    t_checkl(go(SC_ESC), 1, "Esc leaves without asking");
    open_at("FACTORY", "GPC");
    focus_on(PF_FOLDER);
    for (i = 0; i < 5; i++) press(SC_RIGHT);
    t_check(strcmp(pe.pr.folder, "FACTORY") == 0 && pe.folder_pick == PICK_FACTORY, "FACTORY, USER, EMPTY, GAMES, a new one, and round to FACTORY");
    type("zz");
    t_check(strcmp(pe.pr.folder, "FACTORY") == 0 && pe.newfolder[0] == '\0', "typing on FACTORY does nothing");
    t_checkl(save(), 0, "Ctrl+S");
    t_check(strcmp(pe.msg, "Nothing to save") == 0, "has nothing to save");
    focus_on(PF_NAME);
    press(SC_BACK);
    focus_on(PF_FOLDER);
    press(SC_RIGHT);
    t_check(pe.folder_pick == 1 && strcmp(pe.pr.folder, "EMPTY") == 0, "with Name changed, Right goes on from USER");
    press(SC_LEFT);
    press(SC_LEFT);
    t_check(pe.folder_pick == 3, "and Left from USER wraps to the new folder, not FACTORY");
    focus_on(PF_NAME);
    type("c");
    focus_on(PF_FOLDER);
    press(SC_RIGHT);
    t_check(strcmp(pe.pr.folder, "FACTORY") == 0 && pe.folder_pick == PICK_FACTORY, "Name typed back: FACTORY is offered again");
    open_at("FACTORY", "GPC");
    focus_on(PF_TITLE);
    press(SC_BACK);
    focus_on(PF_FOLDER);
    t_check(strcmp(pe.pr.folder, "USER") == 0, "a change moves FACTORY to USER");
    press(SC_LEFT);
    t_check(pe.folder_pick == 3, "Title changed: Left from USER is the new folder, no FACTORY");
    focus_on(PF_TITLE);
    clear_field();
    type("Grand Prix Circuit");
    focus_on(PF_FOLDER);
    press(SC_RIGHT);
    t_check(strcmp(pe.pr.folder, "FACTORY") == 0, "Title typed back: FACTORY is offered");
    open_at("FACTORY", "GPC");
    profed_take(&pe, 0, &chosen);
    focus_on(PF_FOLDER);
    press(SC_LEFT);
    t_check(pe.folder_pick == 3, "a sound changed: no FACTORY");
    t_checkl(patch_read(GPC_DIR "\\ENGINE.RBP", &own, err, sizeof err), 0, err);
    profed_take(&pe, 0, &own);
    press(SC_RIGHT);
    t_check(strcmp(pe.pr.folder, "FACTORY") == 0, "the sound restored: FACTORY is offered");
    t_check(factory_ok(), "the factory files are as they were");

    t_case("Ctrl+E on an untouched ReBeep profile still saves the copy in USER");
    fresh();
    open_at("FACTORY", "GPC");
    focus_on(PF_SOUNDS);
    edit();
    t_checkl(go(SC_ENTER), PA_SAVED, "Save");
    t_check(dos_is_file(USER_DIR "\\GPC\\GPC.RBG") && pe.edit == 1 && factory_ok(), "the copy is written to USER");

    t_case("a player's profile never offers FACTORY");
    open_at("USER", "GPC2");
    focus_on(PF_FOLDER);
    press(SC_LEFT);
    t_check(pe.folder_pick == 3, "Left from USER is the new folder");
    t_check(strcmp(pe.pr.folder, "FACTORY") != 0, "not FACTORY");

    t_case("profed_take: both variants, the octave, the file name kept, the sound marked");
    open_at("USER", "GPC2");
    profed_take(&pe, 1, &chosen);
    _fmemcpy(&got, &pe.pr.sound[1].voice, sizeof got);
    t_check(patch_equal(&got, &chosen) && got.has4 == 1 && got.octave == 5 && got.v4.fb == 3 && got.v4.op[2].v[P_AR] == 11, "all of it");
    t_check(strcmp(got.name, "SQUEAL") == 0, "the voice is still SQUEAL's");
    t_check(pe.pr.sound[1].changed == 1 && pe.pr.sound[0].changed == 0 && profed_unsaved(&pe) == 1 && pe.changed == 0,
            "one changed sound, no changed field");
    _fmemcpy(&got, &pe.pr.sound[0].voice, sizeof got);
    t_check(got.v2.op[0].v[P_AR] == 12, "the other sound is as read");
    profed_take(&pe, 5, &chosen);
    profed_take(&pe, -1, &chosen);
    t_checkl(profed_unsaved(&pe), 1, "a sound out of range is ignored");
    t_check(pe.pr.sound[1].patch[0] == 'S' && _fstrcmp(pe.pr.sound[1].name, "Squeal") == 0, "name and file name stay");
    focus_on(PF_TITLE);
    press(SC_BACK);
    focus_on(PF_NAME);
    press(SC_BACK);
    t_checkl(profed_unsaved(&pe), 3, "a field and a field and a sound");

    t_case("profed_take: a patch equal to the sound's file is no change, and taking it back clears the mark");
    fresh();
    open_at("USER", "GPC2");
    t_checkl(patch_read(USER_DIR "\\GPC2\\ENGINE.RBP", &own, err, sizeof err), 0, err);
    profed_take(&pe, 0, &own);
    t_check(pe.pr.sound[0].changed == 0 && profed_unsaved(&pe) == 0 && pe.changed == 0, "the sound's own patch: no mark");
    profed_take(&pe, 0, &chosen);
    t_check(pe.pr.sound[0].changed == 1 && profed_unsaved(&pe) == 1 && voice_held(0, &chosen), "another patch: marked");
    strcpy(own.name, "OTHER");
    profed_take(&pe, 0, &own);
    t_check(pe.pr.sound[0].changed == 0 && profed_unsaved(&pe) == 0, "the same values from a patch of another name: the mark is gone");
    t_check(voice_held(0, &own) && _fstrcmp(pe.pr.sound[0].voice.name, "ENGINE") == 0, "and the voice is set, still ENGINE's");
    profed_take(&pe, 0, &chosen);
    t_check(pe.pr.sound[0].changed == 1, "marked again");
    profed_take(&pe, 1, &own);
    t_check(pe.pr.sound[1].changed == 1 && profed_unsaved(&pe) == 2, "ENGINE's patch is a change for SQUEAL: each sound against its own file");
    remove(USER_DIR "\\GPC2\\ENGINE.RBP");
    profed_take(&pe, 0, &own);
    t_check(pe.pr.sound[0].changed == 1, "a file that cannot be read counts as different");

    t_case("profed_take on ReBeep's profile: its own patch back is not a first change");
    open_at("FACTORY", "GPC");
    t_checkl(patch_read(GPC_DIR "\\ENGINE.RBP", &own, err, sizeof err), 0, err);
    profed_take(&pe, 0, &own);
    t_check(strcmp(pe.pr.folder, "FACTORY") == 0 && pe.changed == 0 && pe.pr.sound[0].changed == 0 && profed_unsaved(&pe) == 0,
            "nothing is marked, Folder stays FACTORY");
    profed_take(&pe, 0, &chosen);
    t_check(strcmp(pe.pr.folder, "USER") == 0 && pe.changed == PFC_FOLDER && pe.pr.sound[0].changed == 1 && profed_unsaved(&pe) == 2,
            "another patch is the first change");
    profed_take(&pe, 0, &own);
    t_check(pe.pr.sound[0].changed == 0 && strcmp(pe.pr.folder, "USER") == 0 && pe.changed == PFC_FOLDER && profed_unsaved(&pe) == 1,
            "taken back, the sound is clean; Folder is what the change made it, and the one mark left");
    t_check(voice_held(0, &own) && factory_ok(), "the voice is ENGINE's, the factory files are as they were");

    t_case("the origin of the open profile: ReBeep's own is itself, any other is its file's ORIGIN=");
    fresh();
    origin_line = "ORIGIN=ALPHA\r\n";
    profile(USER_DIR, "LINKED", "Linked", 0, 8);
    origin_line = "";
    t_checkl(open_at("FACTORY", "GPC"), 0, err);
    t_check(strcmp(profed_origin(&pe), "GPC") == 0 && strcmp(pe.pr.origin, "GPC") == 0, "ReBeep's GPC: GPC");
    focus_on(PF_NAME);
    clear_field();
    type("xyz");
    t_check(strcmp(pe.pr.name, "XYZ") == 0 && strcmp(profed_origin(&pe), "GPC") == 0, "typing Name changes nothing");
    open_at("USER", "GPC2");
    t_check(profed_origin(&pe)[0] == '\0', "a copy made before the line existed has none");
    open_at("USER", "LINKED");
    t_check(strcmp(profed_origin(&pe), "ALPHA") == 0, "a copy's is what its file says");
    focus_on(PF_NAME);
    clear_field();
    type("gpc");
    focus_on(PF_FOLDER);
    press(SC_RIGHT);
    t_check(strcmp(pe.pr.name, "GPC") == 0 && strcmp(profed_origin(&pe), "ALPHA") == 0, "never from the Name or Folder fields as typed");

    t_case("ORIGIN= travels: a copy of ReBeep's profile, and a copy of that copy, keep it");
    fresh();
    open_at("FACTORY", "GPC");
    focus_on(PF_TITLE);
    type("!");
    t_checkl(save(), PA_SAVED, "ReBeep's GPC saved as USER\\GPC");
    t_check(pe.factory == 0 && strcmp(profed_origin(&pe), "GPC") == 0, "the saved copy still knows its origin");
    t_checkl(load_disk("USER", "GPC"), 0, err);
    t_check(strcmp(chk.origin, "GPC") == 0, "and so does the file");
    open_at("USER", "GPC");
    t_check(strcmp(profed_origin(&pe), "GPC") == 0, "opened again from the list");
    focus_on(PF_NAME);
    clear_field();
    type("gpc3");
    t_checkl(save(), 0, "Copy or move?");
    t_checkl(go(SC_ENTER), PA_SAVED, "Copy");
    t_checkl(load_disk("USER", "GPC3"), 0, err);
    t_check(strcmp(chk.origin, "GPC") == 0 && strcmp(profed_origin(&pe), "GPC") == 0, "the copy of the copy has it");
    r = disk(USER_DIR "\\GPC3\\GPC3.RBG", text, sizeof text - 1);
    text[r > 0 ? r : 0] = '\0';
    t_check(strstr(text, "\r\nORIGIN=GPC\r\n") != NULL, "the line is in the file, as it was");
    focus_on(PF_TITLE);
    type("?");
    t_checkl(save(), PA_SAVED, "saved in place");
    r = disk(USER_DIR "\\GPC3\\GPC3.RBG", text, sizeof text - 1);
    text[r > 0 ? r : 0] = '\0';
    t_check(strstr(text, "\r\nORIGIN=GPC\r\n") != NULL, "a save in place keeps it");

    t_case("the chooser's bank: the sounds of the open profile's origin, and taking one back");
    fresh();
    t_checkl(lib_open(&lib, PROG, NULL), 0, "open the patch list");
    t_checkl(lib_load(&lib, NULL, NULL), 0, "read it: nothing in the tree");
    origin_line = "ORIGIN=ALPHA\r\n";
    profile(USER_DIR, "LINKED", "Linked", 0, 8);
    origin_line = "";
    open_at("USER", "GPC2");
    t_checkl(origin_add(&lib, &pl, profed_origin(&pe)), -1, "no origin, no bank");
    open_at("USER", "LINKED");
    t_checkl(origin_add(&lib, &pl, profed_origin(&pe)), -1, "an origin that is no factory profile, no bank");
    t_checkl(lib_count(&lib), 0, "the list is as it was");
    open_at("FACTORY", "GPC");
    focus_on(PF_TITLE);
    type("!");
    t_checkl(save(), PA_SAVED, "a copy of ReBeep's GPC");
    open_at("USER", "GPC");
    t_checkl(origin_add(&lib, &pl, profed_origin(&pe)), 0, "the copy has the bank");
    t_check(lib_count(&lib) == 2 && lib_origin_count(&lib) == 2, "ENGINE and SQUEAL");
    lib_path(&lib, 1, path, sizeof path);
    t_check(strcmp(path, PROG "FACTORY\\PROFILES\\GPC\\SQUEAL.RBP") == 0, path);
    profed_take(&pe, 0, &chosen);
    t_check(pe.pr.sound[0].changed == 1, "another patch for Engine: marked");
    t_checkl(lib_path(&lib, 0, path, sizeof path), 0, "ENGINE's path in the bank");
    t_checkl(patch_read(path, &own, err, sizeof err), 0, err);
    profed_take(&pe, 0, &own);
    t_check(pe.pr.sound[0].changed == 0 && profed_unsaved(&pe) == 0, "taking ENGINE from the bank: the mark is gone");
    lib_origin_drop(&lib);
    t_checkl(lib_count(&lib), 0, "the bank goes");
    lib_free(&lib);

    t_case("Ctrl+S with nothing changed says so and writes nothing");
    fresh();
    open_at("USER", "GPC2");
    t_checkl(save(), 0, "stays");
    t_check(pe.prompt == PP_NONE && has("Nothing") && pe.saved == 0, "says so");
    open_at("FACTORY", "GPC");
    t_checkl(save(), 0, "ReBeep's own too");
    t_check(factory_ok() && plib_find(&pl, "USER", "GPC") < 0, "no copy");

    t_case("saving the player's own profile in place: Title and sounds");
    fresh();
    open_at("USER", "GPC2");
    focus_on(PF_TITLE);
    clear_field();
    type("  New title ");
    profed_take(&pe, 0, &chosen);
    t_checkl(profed_unsaved(&pe), 2, "a Title and a sound");
    t_checkl(save(), PA_SAVED, "saved, and stays");
    t_check(pe.prompt == PP_NONE && pe.saved == 1 && pe.changed == 0 && profed_unsaved(&pe) == 0 && pe.pr.sound[0].changed == 0,
            "no mark left");
    t_check(strcmp(pe.pr.title, "New title") == 0 && strcmp(pe.from_title, "New title") == 0, "the trimmed Title is what is kept");
    t_check(strcmp(pe.msg, "Saved USER\\GPC2") == 0 && pe.msgRole == R_TEXT, pe.msg);
    t_checkl(load_disk("USER", "GPC2"), 0, err);
    t_check(strcmp(chk.title, "New title") == 0, "and written");
    t_check(voice_is(0, &chosen) && strcmp(got.name, "ENGINE") == 0, "the chosen patch is ENGINE's voice on disk");
    _fmemcpy(&got, &chk.sound[1].voice, sizeof got);
    t_check(got.v2.op[0].v[P_AR] == 5, "SQUEAL is as it was");
    t_check(strcmp(files_in(USER_DIR "\\GPC2"), "ENGINE.RBP EXTRA.TXT GPC2.RBG SQUEAL.RBP") == 0, listing);
    t_check(pl.count == 5 && plib_find(&pl, "USER", "GPC2") >= 0, "no profile was added or lost");
    t_check(strcmp(pe.from_name, "GPC2") == 0 && pe.factory == 0, "still the same profile");
    t_check(factory_ok(), "the factory files are as they were");

    t_case("Copy: the new place gets the edits, the old one is kept");
    fresh();
    open_at("USER", "GPC2");
    profed_take(&pe, 0, &chosen);
    focus_on(PF_NAME);
    clear_field();
    type("loudeng");
    t_checkl(pe.changed, PFC_NAME, "Name changed");
    t_checkl(save(), 0, "Copy or move? opens");
    t_check(pe.prompt == PP_COPYMOVE && pe.btn == 0 && profed_buttons(&pe) == 3, "Copy has the focus");
    t_check(strcmp(profed_prompt_title(&pe), "Copy or move?") == 0 && strcmp(profed_button(&pe, 0), "Copy") == 0 &&
            strcmp(profed_button(&pe, 1), "Move") == 0 && strcmp(profed_button(&pe, 2), "Cancel") == 0, "its buttons");
    t_check(pe.nsay == 3 && says(0, ' ', "Copy:", "USER\\LOUDENG, and keep USER\\GPC2") &&
            says(1, ' ', "Move:", "USER\\GPC2 becomes USER\\LOUDENG") && says(2, ' ', "To load:", "REBEEP /G:USER\\LOUDENG"), "its lines");
    t_check(!dos_is_dir(USER_DIR "\\LOUDENG"), "nothing is written before the choice");
    t_checkl(go(SC_ENTER), PA_SAVED, "Enter takes Copy");
    t_check(pe.prompt == PP_NONE && pe.changed == 0 && profed_unsaved(&pe) == 0 && pe.factory == 0, "saved: no mark left");
    t_check(strcmp(pe.from_name, "LOUDENG") == 0 && strcmp(pe.from_folder, "USER") == 0 && pe.saved == 1, "the screen shows the copy");
    profed_load_line(&pe, listing, sizeof listing);
    t_check(strcmp(listing, "REBEEP /G:USER\\LOUDENG") == 0, listing);
    t_checkl(load_disk("USER", "LOUDENG"), 0, err);
    t_check(voice_is(0, &chosen) && strcmp(chk.title, "Grand Prix, loud engine") == 0, "the edits are in the copy");
    t_check(strcmp(files_in(USER_DIR "\\LOUDENG"), "ENGINE.RBP EXTRA.TXT LOUDENG.RBG SQUEAL.RBP") == 0, listing);
    t_checkl(load_disk("USER", "GPC2"), 0, err);
    _fmemcpy(&got, &chk.sound[0].voice, sizeof got);
    t_check(got.v2.op[0].v[P_AR] == 12 && strcmp(files_in(USER_DIR "\\GPC2"), "ENGINE.RBP EXTRA.TXT GPC2.RBG SQUEAL.RBP") == 0,
            "the old profile is as it was");
    t_check(plib_find(&pl, "USER", "LOUDENG") >= 0 && plib_find(&pl, "USER", "GPC2") >= 0, "both are listed after the re-read");

    t_case("Move: the edits go to the new place and the old one is removed");
    fresh();
    open_at("USER", "GPC2");
    profed_take(&pe, 0, &chosen);
    focus_on(PF_NAME);
    clear_field();
    type("moved");
    save();
    t_checkl(press(SC_RIGHT), PA_NONE, "Right");
    t_checkl(pe.btn, 1, "moves the focus to Move");
    t_checkl(go(SC_ENTER), PA_SAVED, "Enter picks it");
    t_check(!dos_is_dir(USER_DIR "\\GPC2") && dos_is_dir(USER_DIR) && dos_is_file(USER_DIR "\\MOVED\\MOVED.RBG"), "the old folder is gone");
    t_checkl(load_disk("USER", "MOVED"), 0, err);
    t_check(voice_is(0, &chosen) && strcmp(files_in(USER_DIR "\\MOVED"), "ENGINE.RBP EXTRA.TXT MOVED.RBG SQUEAL.RBP") == 0, "the new one holds the edits");
    t_check(plib_find(&pl, "USER", "GPC2") < 0 && plib_find(&pl, "USER", "MOVED") >= 0, "the list was read again");
    t_check(strcmp(pe.from_name, "MOVED") == 0 && pe.saved == 1, "and the screen shows it");

    t_case("a move into a new folder: the list read again finds it among Folder's choices");
    fresh();
    open_at("USER", "GPC2");
    focus_on(PF_FOLDER);
    for (i = 0; i < 3; i++) press(SC_RIGHT);
    type("alpha");
    t_checkl(save(), 0, "Copy or move?");
    t_check(says(0, ' ', "Copy:", "ALPHA\\GPC2, and keep USER\\GPC2") && says(1, ' ', "Move:", "USER\\GPC2 becomes ALPHA\\GPC2"), "its lines");
    t_checkl(go(SC_M), PA_SAVED, "M is Move");
    t_check(dos_is_file(PROFS "\\ALPHA\\GPC2\\GPC2.RBG") && !dos_is_dir(USER_DIR "\\GPC2"), "moved");
    t_check(pl.nfolders == 3 && _fstrcmp(pl.folders[0], "ALPHA") == 0, "ALPHA is now the first of the folders");
    t_check(strcmp(pe.from_folder, "ALPHA") == 0 && pe.changed == 0, "the screen shows it");
    focus_on(PF_FOLDER);
    press(SC_RIGHT);
    t_check(pe.folder_pick == 2 && strcmp(pe.pr.folder, "EMPTY") == 0 && pe.changed == PFC_FOLDER, "Right is the folder after ALPHA, as the list now has it");
    press(SC_LEFT);
    t_check(pe.folder_pick == 1 && strcmp(pe.pr.folder, "ALPHA") == 0 && pe.changed == 0, "and Left is ALPHA again, no mark");

    t_case("Copy or move?: names at the limit are said whole, and drawn inside the window's frame");
    fresh();
    profile(PROFS "\\HEXXHEXX", "GPCGPC00", "Long names", 0, 6);
    open_at("HEXXHEXX", "GPCGPC00");
    focus_on(PF_NAME);
    press(SC_BACK);
    type("1");
    t_checkl(save(), 0, "Copy or move? opens");
    t_check(says(0, ' ', "Copy:", "HEXXHEXX\\GPCGPC01, and keep HEXXHEXX\\GPCGPC00") &&
            says(1, ' ', "Move:", "HEXXHEXX\\GPCGPC00 becomes HEXXHEXX\\GPCGPC01") &&
            says(2, ' ', "To load:", "REBEEP /G:HEXXHEXX\\GPCGPC01"), "its lines, whole");
    video_fill(0, 0, VIDEO_COLS, VIDEO_ROWS, ' ', 0x07);
    prompt_draw(&pe);
    r = last_bar(8);
    t_check(r > 0 && r + 1 < VIDEO_COLS && last_bar(9) == r && last_bar(10) == r && last_bar(11) == r, "the frame is whole beside each line");
    for (i = 0; i < pe.nsay; i++) {
        int at = find_on_row(9 + i, pe.say[i].value);

        t_check(at >= 0 && at + (int)strlen(pe.say[i].value) < r, "a line is drawn whole, inside the frame");
    }
    t_checkl(prompt_hit(&pe, r, 9), 3, "the window's right frame is the window");
    t_checkl(prompt_hit(&pe, r + 1, 9), -1, "and the cell after it is outside");
    i = find_on_row(14, "ove");
    t_check(i >= 0 && prompt_hit(&pe, i, 14) == 1, "Move's button is where it is drawn");
    t_checkl(go(SC_M), PA_SAVED, "M is Move");
    t_check(dos_is_file(PROFS "\\HEXXHEXX\\GPCGPC01\\GPCGPC01.RBG") && !dos_is_dir(PROFS "\\HEXXHEXX\\GPCGPC00"), "moved");
    t_checkl(load_disk("HEXXHEXX", "GPCGPC01"), 0, err);

    t_case("Copy or move?: the letters, Cancel and Esc write nothing");
    fresh();
    open_at("USER", "GPC2");
    focus_on(PF_NAME);
    type("x");
    save();
    t_check(go(SC_C) == 0 && pe.prompt == PP_NONE && !dos_is_dir(USER_DIR "\\GPC2X"), "C is Cancel, never Copy");
    t_check(profed_unsaved(&pe) == 1 && pe.saved == 0 && pe.pend == 0, "the change is still there");
    save();
    t_checkl(go(SC_ESC), 0, "Esc");
    t_check(pe.prompt == PP_NONE && !dos_is_dir(USER_DIR "\\GPC2X"), "is Cancel");
    save();
    press(SC_RIGHT);
    press(SC_RIGHT);
    t_checkl(pe.btn, 2, "Cancel focused");
    press(SC_RIGHT);
    t_checkl(pe.btn, 0, "wraps");
    press(SC_LEFT);
    t_checkl(pe.btn, 2, "both ways");
    press(SC_TAB);
    t_checkl(pe.btn, 0, "Tab goes on");
    press(SC_Z);
    press(SC_S);
    t_check(pe.prompt == PP_COPYMOVE && !dos_is_dir(USER_DIR "\\GPC2X"), "S and Z pick nothing here");
    press(SC_RIGHT);
    t_checkl(go(SC_ENTER), PA_SAVED, "Enter on Move");
    t_check(!dos_is_dir(USER_DIR "\\GPC2") && dos_is_file(USER_DIR "\\GPC2X\\GPC2X.RBG"), "moved");

    t_case("a copy onto a taken name: the replace prompt follows the choice");
    fresh();
    open_at("USER", "GPC2");
    profed_take(&pe, 0, &chosen);
    focus_on(PF_NAME);
    clear_field();
    type("taken");
    save();
    t_checkl(go(SC_ENTER), 0, "Copy leads to the replace prompt");
    t_check(pe.prompt == PP_REPLACE && pe.btn == 0 && profed_buttons(&pe) == 2, "Save has the focus");
    t_check(strcmp(profed_prompt_title(&pe), "Save your copy") == 0 && strcmp(profed_button(&pe, 0), "Save") == 0 &&
            strcmp(profed_button(&pe, 1), "Cancel") == 0, "Save and Cancel");
    t_check(pe.nsay == 3 && says(0, ' ', "Copies:", "USER\\GPC2 to USER\\TAKEN") &&
            says(1, '!', "Replaces:", "USER\\TAKEN, your earlier copy") && says(2, ' ', "To load:", "REBEEP /G:USER\\TAKEN"), "its lines");
    t_check(strcmp(files_in(USER_DIR "\\TAKEN"), "ENGINE.RBP OLD.TXT TAKEN.RBG") == 0, "nothing is written yet");
    t_checkl(go(SC_ESC), 0, "Esc");
    t_check(pe.prompt == PP_NONE && strcmp(files_in(USER_DIR "\\TAKEN"), "ENGINE.RBP OLD.TXT TAKEN.RBG") == 0 && profed_unsaved(&pe) == 2,
            "is Cancel: nothing written, the edits stay");
    save();
    go(SC_ENTER);
    t_check(pe.prompt == PP_REPLACE, "again");
    t_check(go(SC_C) == 0 && pe.prompt == PP_NONE && strcmp(files_in(USER_DIR "\\TAKEN"), "ENGINE.RBP OLD.TXT TAKEN.RBG") == 0, "C is Cancel");
    save();
    go(SC_ENTER);
    t_checkl(go(SC_S), PA_SAVED, "S is Save");
    t_check(strcmp(files_in(USER_DIR "\\TAKEN"), "ENGINE.RBP EXTRA.TXT SQUEAL.RBP TAKEN.RBG") == 0, listing);
    t_checkl(load_disk("USER", "TAKEN"), 0, err);
    t_check(voice_is(0, &chosen) && chk.nsounds == 2 && dos_is_dir(USER_DIR "\\GPC2"), "the copy replaced it, the old one stays");

    t_case("a move onto a taken name");
    fresh();
    open_at("USER", "GPC2");
    focus_on(PF_NAME);
    clear_field();
    type("taken");
    save();
    go(SC_M);
    t_check(pe.prompt == PP_REPLACE && says(0, ' ', "Moves:", "USER\\GPC2 to USER\\TAKEN") && says(1, '!', "Replaces:", "USER\\TAKEN, your earlier copy"),
            "the replace prompt follows Move");
    t_checkl(go(SC_ENTER), PA_SAVED, "Save");
    t_check(!dos_is_dir(USER_DIR "\\GPC2") && strcmp(files_in(USER_DIR "\\TAKEN"), "ENGINE.RBP EXTRA.TXT SQUEAL.RBP TAKEN.RBG") == 0, "moved over it");

    t_case("ReBeep's profile: a copy to the fields' Folder and Name");
    fresh();
    open_at("FACTORY", "GPC");
    focus_on(PF_TITLE);
    clear_field();
    type("My Grand Prix ");
    profed_take(&pe, 0, &chosen);
    t_check(strcmp(pe.pr.folder, "USER") == 0 && profed_unsaved(&pe) == 3, "Folder USER, a Title, a sound");
    t_checkl(save(), PA_SAVED, "no copy-or-move: it is a copy");
    t_check(pe.prompt == PP_NONE && pe.factory == 0 && pe.changed == 0 && profed_unsaved(&pe) == 0, "saved: it is your profile now");
    t_check(strcmp(pe.from_folder, "USER") == 0 && strcmp(pe.from_name, "GPC") == 0, "from_* is the copy");
    profed_load_line(&pe, listing, sizeof listing);
    t_check(strcmp(listing, "REBEEP /G:USER\\GPC") == 0, listing);
    t_checkl(load_disk("USER", "GPC"), 0, err);
    t_check(strcmp(chk.title, "My Grand Prix") == 0 && voice_is(0, &chosen), "the copy has the edits");
    _fmemcpy(&got, &chk.sound[1].voice, sizeof got);
    t_check(got.v2.op[0].v[P_AR] == 5 && strcmp(files_in(USER_DIR "\\GPC"), "ENGINE.RBP GPC.RBG SQUEAL.RBP") == 0, "and the rest of GPC");
    t_check(factory_ok(), "ReBeep's GPC is byte for byte as it was");
    t_check(plib_find(&pl, "FACTORY", "GPC") == 0 && plib_find(&pl, "USER", "GPC") >= 0, "both are listed");
    focus_on(PF_FOLDER);
    press(SC_RIGHT);
    t_check(pe.folder_pick == 1 && strcmp(pe.pr.folder, "EMPTY") == 0, "Folder steps on from USER");

    t_case("ReBeep's profile: a new Name, a new folder, and the replace warning");
    fresh();
    open_at("FACTORY", "GPC");
    focus_on(PF_NAME);
    clear_field();
    type("gpcx");
    t_checkl(save(), PA_SAVED, "copied as USER\\GPCX");
    t_check(dos_is_file(USER_DIR "\\GPCX\\GPCX.RBG") && strcmp(files_in(USER_DIR "\\GPCX"), "ENGINE.RBP GPCX.RBG SQUEAL.RBP") == 0, listing);
    open_at("FACTORY", "GPC");
    focus_on(PF_FOLDER);
    for (i = 0; i < 4; i++) press(SC_RIGHT);
    t_check(pe.folder_pick == 3 && pe.pr.folder[0] == '\0', "the new folder");
    type("fans");
    t_checkl(save(), PA_SAVED, "into a new folder");
    t_check(dos_is_file(PROFS "\\FANS\\GPC\\GPC.RBG") && pl.nfolders == 3, "made, and listed");
    open_at("FACTORY", "GPC");
    focus_on(PF_TITLE);
    type("!");
    t_checkl(save(), PA_SAVED, "a first copy under the same name");
    open_at("FACTORY", "GPC");
    focus_on(PF_TITLE);
    clear_field();
    type("Second");
    t_checkl(save(), 0, "a second one finds the name taken");
    t_check(pe.prompt == PP_REPLACE && pe.btn == 0, "the replace prompt opens first, Save focused");
    t_check(pe.nsay == 3 && says(0, ' ', "Copies:", "GPC to USER\\GPC") && says(1, '!', "Replaces:", "USER\\GPC, your earlier copy") &&
            says(2, ' ', "To load:", "REBEEP /G:USER\\GPC"), "its lines");
    t_checkl(load_disk("USER", "GPC"), 0, err);
    t_check(strcmp(chk.title, "Grand Prix Circuit!") == 0, "the earlier copy is still there");
    go(SC_ESC);
    t_check(pe.prompt == PP_NONE && pe.factory == 1 && profed_unsaved(&pe) == 2 && pe.saved == 0, "Cancel keeps the edits and writes nothing");
    t_checkl(load_disk("USER", "GPC"), 0, err);
    t_check(strcmp(chk.title, "Grand Prix Circuit!") == 0, "still the earlier copy");
    t_checkl(save(), 0, "again");
    t_checkl(go(SC_ENTER), PA_SAVED, "Save replaces");
    t_checkl(load_disk("USER", "GPC"), 0, err);
    t_check(strcmp(chk.title, "Second") == 0, "the new copy");
    t_check(factory_ok(), "ReBeep's GPC is byte for byte as it was");

    t_case("refusals: Name");
    fresh();
    open_at("USER", "GPC2");
    focus_on(PF_NAME);
    clear_field();
    t_check(refused("Name"), "an empty Name");
    type("123");
    t_check(refused("Name"), "digits only");
    clear_field();
    type("com1");
    t_check(refused("Name"), "a DOS device");
    press(SC_BACK);
    press(SC_BACK);
    press(SC_BACK);
    press(SC_BACK);
    type("a b");
    t_check(strcmp(pe.pr.name, "AB") == 0, "a space is no name character");
    t_check(!dos_is_dir(USER_DIR "\\AB") && dos_is_dir(USER_DIR "\\GPC2") && pe.msgRole == R_WARNING, "nothing was made");

    t_case("refusals: a new Folder");
    fresh();
    open_at("USER", "GPC2");
    focus_on(PF_FOLDER);
    for (i = 0; i < 3; i++) press(SC_RIGHT);
    t_check(refused("Folder"), "an empty new Folder");
    type("factory");
    t_check(refused("FACTORY"), "FACTORY");
    clear_field();
    type("user");
    t_check(refused("USER"), "USER");
    clear_field();
    type("con");
    t_check(refused("Folder"), "a DOS device");
    clear_field();
    type("123");
    t_check(refused("Folder"), "digits only");
    t_check(!dos_is_dir(PROFS "\\FACTORY") && !dos_is_dir(PROFS "\\USER\\GPC2\\GPC2") && factory_ok(), "nothing was made");

    t_case("refusals: Title");
    fresh();
    open_at("USER", "GPC2");
    focus_on(PF_TITLE);
    clear_field();
    t_check(refused("Title"), "empty");
    type("   ");
    t_check(refused("Title"), "only spaces");
    type("a");
    t_checkl(save(), PA_SAVED, "a letter after the spaces saves, trimmed");
    t_check(strcmp(pe.pr.title, "a") == 0, "kept trimmed");
    open_at("USER", "GPC2");
    t_check(strcmp(pe.pr.title, "a") == 0, "and read back so");

    t_case("refusals: the file would pass 4,096 bytes");
    fresh();
    t_checkl(open_at("USER", "BIG"), 0, err);
    focus_on(PF_TITLE);
    type("x");
    t_check(refused("4,096"), "a Title one longer is refused");
    t_checkl(disk(USER_DIR "\\BIG\\BIG.RBG", text, sizeof text), BIG_BYTES, "the file is as it was");
    t_check(strcmp(pe.pr.title, "Bigx") == 0 && (pe.changed & PFC_TITLE), "the edit stays");
    press(SC_BACK);
    press(SC_BACK);
    t_checkl(save(), PA_SAVED, "a Title one shorter saves");
    t_checkl(disk(USER_DIR "\\BIG\\BIG.RBG", text, sizeof text), BIG_BYTES - 1, "and the file is a byte shorter");
    t_checkl(load_disk("USER", "BIG"), 0, err);
    t_check(strcmp(chk.title, "Bi") == 0, "with the new Title");

    t_case("a failed write keeps the old files and says why");
    fresh();
    open_at("USER", "GPC2");
    focus_on(PF_TITLE);
    type("!");
    put_text(USER_DIR "\\GPC2\\GPC2.$$$", "in the way");
    _dos_setfileattr(USER_DIR "\\GPC2\\GPC2.$$$", _A_RDONLY);
    t_checkl(save(), 0, "refused");
    t_check(pe.msgRole == R_WARNING && (has("write") || has("Disk") || has("Read-only")) && pe.pend == 0 && pe.saved == 0, pe.msg);
    t_check(pe.prompt == PP_NONE && (pe.changed & PFC_TITLE) && strcmp(pe.from_title, "Grand Prix, loud engine") == 0, "the edit and its mark stay");
    t_checkl(load_disk("USER", "GPC2"), 0, err);
    t_check(strcmp(chk.title, "Grand Prix, loud engine") == 0, "the old file is kept");
    _dos_setfileattr(USER_DIR "\\GPC2\\GPC2.$$$", _A_NORMAL);
    remove(USER_DIR "\\GPC2\\GPC2.$$$");
    t_checkl(save(), PA_SAVED, "saves once the way is clear");
    t_checkl(load_disk("USER", "GPC2"), 0, err);
    t_check(strcmp(chk.title, "Grand Prix, loud engine!") == 0, "written");

    t_case("a failed sound write keeps its mark");
    fresh();
    open_at("USER", "GPC2");
    profed_take(&pe, 0, &chosen);
    put_text(USER_DIR "\\GPC2\\ENGINE.$$$", "in the way");
    _dos_setfileattr(USER_DIR "\\GPC2\\ENGINE.$$$", _A_RDONLY);
    t_checkl(save(), 0, "refused");
    t_check(pe.pr.sound[0].changed == 1 && profed_unsaved(&pe) == 1, "the sound is still marked");
    _dos_setfileattr(USER_DIR "\\GPC2\\ENGINE.$$$", _A_NORMAL);
    remove(USER_DIR "\\GPC2\\ENGINE.$$$");
    t_checkl(save(), PA_SAVED, "and saves later");
    t_checkl(load_disk("USER", "GPC2"), 0, err);
    t_check(voice_is(0, &chosen), "with the voice");

    t_case("a failed copy leaves the old profile alone, for Copy and for Move");
    fresh();
    open_at("USER", "GPC2");
    dos_make_dir(USER_DIR "\\BLOCK");
    put_text(USER_DIR "\\BLOCK\\ENGINE.$$$", "in the way");
    _dos_setfileattr(USER_DIR "\\BLOCK\\ENGINE.$$$", _A_RDONLY);
    focus_on(PF_NAME);
    clear_field();
    type("block");
    save();
    t_checkl(go(SC_ENTER), 0, "Copy fails");
    t_check(pe.msgRole == R_WARNING && pe.prompt == PP_NONE && pe.saved == 0 && pe.factory == 0 && strcmp(pe.from_name, "GPC2") == 0, pe.msg);
    t_check(err[0] != '\0', "with the copy's own reason");
    t_check(strcmp(files_in(USER_DIR "\\BLOCK"), "ENGINE.$$$") == 0, "the target holds nothing the copy made");
    t_check(strcmp(files_in(USER_DIR "\\GPC2"), "ENGINE.RBP EXTRA.TXT GPC2.RBG SQUEAL.RBP") == 0, "the source has every file");
    t_check((pe.changed & PFC_NAME) && profed_unsaved(&pe) == 1, "the edit stays");
    save();
    t_checkl(go(SC_M), 0, "Move fails the same way");
    t_check(strcmp(files_in(USER_DIR "\\GPC2"), "ENGINE.RBP EXTRA.TXT GPC2.RBG SQUEAL.RBP") == 0 && pe.saved == 0, "and the source stays");
    _dos_setfileattr(USER_DIR "\\BLOCK\\ENGINE.$$$", _A_NORMAL);

    t_case("leaving: Esc with nothing changed goes");
    fresh();
    open_at("USER", "GPC2");
    t_checkl(go(SC_ESC), 1, "leaves");
    t_check(pe.prompt == PP_NONE, "no prompt");

    t_case("leaving with changes: the prompt, Cancel, Discard");
    open_at("USER", "GPC2");
    profed_take(&pe, 0, &chosen);
    t_checkl(go(SC_ESC), 0, "stays");
    t_check(pe.prompt == PP_LEAVE && pe.btn == 0 && profed_buttons(&pe) == 3, "the prompt opens with Save focused");
    t_check(strcmp(profed_prompt_title(&pe), "Unsaved changes") == 0 && strcmp(profed_button(&pe, 0), "Save") == 0 &&
            strcmp(profed_button(&pe, 1), "Discard") == 0 && strcmp(profed_button(&pe, 2), "Cancel") == 0, "Save, Discard, Cancel");
    t_check(pe.nsay == 1 && says(0, ' ', "", "\"GPC2\" is not saved."), "its line");
    t_checkl(go(SC_ESC), 0, "Esc");
    t_check(pe.prompt == PP_NONE && profed_unsaved(&pe) == 1 && pe.pend == 0, "is Cancel: back on the screen, still changed");
    go(SC_ESC);
    t_checkl(go(SC_C), 0, "C");
    t_check(pe.prompt == PP_NONE && profed_unsaved(&pe) == 1, "is Cancel too");
    go(SC_ESC);
    press(SC_RIGHT);
    t_checkl(pe.btn, 1, "Right is Discard");
    t_checkl(go(SC_ENTER), 1, "Enter on it leaves");
    t_check(pe.saved == 0, "without a save");
    t_checkl(load_disk("USER", "GPC2"), 0, err);
    _fmemcpy(&got, &chk.sound[0].voice, sizeof got);
    t_check(got.v2.op[0].v[P_AR] == 12, "the file is as it was");
    go(SC_ESC);
    t_checkl(go(SC_D), 1, "D is Discard");

    t_case("leaving with Save: the save runs and then it leaves");
    fresh();
    open_at("USER", "GPC2");
    profed_take(&pe, 0, &chosen);
    go(SC_ESC);
    t_checkl(go(SC_ENTER), 1, "Save in place leaves");
    t_check(pe.saved == 1 && profed_unsaved(&pe) == 0, "saved");
    t_checkl(load_disk("USER", "GPC2"), 0, err);
    t_check(voice_is(0, &chosen), "written");
    open_at("USER", "GPC2");
    profed_take(&pe, 1, &chosen);
    go(SC_ESC);
    t_checkl(go(SC_S), 1, "S is Save");
    t_check(pe.saved == 1, "saved");
    open_at("USER", "GPC2");
    focus_on(PF_NAME);
    type("y");
    go(SC_ESC);
    t_checkl(go(SC_ENTER), 0, "with a new Name it goes on to Copy or move?");
    t_check(pe.prompt == PP_COPYMOVE && !dos_is_dir(USER_DIR "\\GPC2Y"), "and stays until it is answered");
    t_checkl(go(SC_ENTER), 1, "Copy saves and leaves");
    t_check(dos_is_file(USER_DIR "\\GPC2Y\\GPC2Y.RBG") && dos_is_dir(USER_DIR "\\GPC2"), "the copy is there");
    open_at("USER", "GPC2");
    focus_on(PF_NAME);
    clear_field();
    type("taken");
    go(SC_ESC);
    go(SC_ENTER);
    go(SC_ENTER);
    t_check(pe.prompt == PP_REPLACE && pe.pend == PA_BACK + 1, "a taken name asks to replace first");
    t_checkl(go(SC_ESC), 0, "Cancel");
    t_check(pe.pend == 0 && pe.prompt == PP_NONE && profed_unsaved(&pe) == 1, "stays on the screen, still changed");
    go(SC_ESC);
    go(SC_ENTER);
    go(SC_ENTER);
    t_checkl(go(SC_ENTER), 1, "Save replaces and leaves");
    t_check(strcmp(files_in(USER_DIR "\\TAKEN"), "ENGINE.RBP EXTRA.TXT SQUEAL.RBP TAKEN.RBG") == 0, "replaced");

    t_case("leaving with Save, refused: the screen stays with the reason");
    fresh();
    open_at("USER", "GPC2");
    focus_on(PF_NAME);
    clear_field();
    go(SC_ESC);
    t_checkl(go(SC_ENTER), 0, "stays");
    t_check(pe.prompt == PP_NONE && pe.msgRole == R_WARNING && has("Name") && pe.pend == 0 && profed_unsaved(&pe) == 1, "with the reason");
    open_at("USER", "GPC2");
    focus_on(PF_TITLE);
    type("!");
    put_text(USER_DIR "\\GPC2\\GPC2.$$$", "in the way");
    _dos_setfileattr(USER_DIR "\\GPC2\\GPC2.$$$", _A_RDONLY);
    go(SC_ESC);
    t_checkl(go(SC_ENTER), 0, "a failed write stays");
    t_check(pe.prompt == PP_NONE && pe.pend == 0 && profed_unsaved(&pe) == 1 && pe.msgRole == R_WARNING, "with the reason");
    _dos_setfileattr(USER_DIR "\\GPC2\\GPC2.$$$", _A_NORMAL);

    t_case("ReBeep's profile: leaving with a change asks, and Save makes the copy");
    fresh();
    open_at("FACTORY", "GPC");
    profed_take(&pe, 0, &chosen);
    t_checkl(go(SC_ESC), 0, "asks");
    t_check(pe.prompt == PP_LEAVE && says(0, ' ', "", "\"GPC\" is not saved."), "its line");
    t_checkl(go(SC_ENTER), 1, "Save copies it and leaves");
    t_check(dos_is_file(USER_DIR "\\GPC\\GPC.RBG") && factory_ok(), "a copy, ReBeep's own untouched");

    t_case("Ctrl+E on ReBeep's profile: save your copy first");
    fresh();
    open_at("FACTORY", "GPC");
    focus_on(PF_SOUNDS + 1);
    t_checkl(edit(), 0, "the editor does not open yet");
    t_check(pe.prompt == PP_FIRSTCOPY && pe.btn == 0 && pe.edit == 2, "the prompt is open, Save focused, the sound is pending");
    t_check(strcmp(profed_prompt_title(&pe), "Save your copy first") == 0 && profed_buttons(&pe) == 2 &&
            strcmp(profed_button(&pe, 0), "Save") == 0 && strcmp(profed_button(&pe, 1), "Cancel") == 0, "its title and buttons");
    t_check(pe.nsay == 2 && says(0, ' ', "", "The patch editor changes only your own profiles.") &&
            says(1, ' ', "", "Save your copy, USER\\GPC, first?"), "its lines name the copy, USER\\GPC");
    t_check(pe.factory == 1 && strcmp(pe.pr.folder, "FACTORY") == 0 && !dos_is_dir(USER_DIR "\\GPC"), "nothing is changed or written");
    t_checkl(go(SC_ESC), 0, "Cancel stays");
    t_check(pe.prompt == PP_NONE && pe.edit == 0 && pe.factory == 1 && pe.changed == 0 && !dos_is_dir(USER_DIR "\\GPC"),
            "the edit is dropped, ReBeep's profile untouched");
    edit();
    t_checkl(go(SC_C), 0, "C is Cancel");
    t_check(pe.prompt == PP_NONE && pe.edit == 0, "and drops it as well");
    edit();
    t_checkl(go(SC_ENTER), PA_SAVED, "Save makes the copy and reports the save");
    t_check(pe.edit == 2 && pe.prompt == PP_NONE && pe.saved == 1, "the edit is pending, nothing between");
    t_check(pe.factory == 0 && strcmp(pe.from_folder, "USER") == 0 && strcmp(pe.from_name, "GPC") == 0 && profed_unsaved(&pe) == 0,
            "the screen is now the copy, USER\\GPC");
    t_check(plib_find(&pl, "USER", "GPC") >= 0 && strcmp(files_in(USER_DIR "\\GPC"), "ENGINE.RBP GPC.RBG SQUEAL.RBP") == 0,
            "the profiles read again list it, with every file");
    t_check(factory_ok(), "ReBeep's GPC is byte for byte as it was");

    t_case("Ctrl+E on ReBeep's profile: a taken copy, and the fields as they stand");
    open_at("FACTORY", "GPC");
    focus_on(PF_SOUNDS);
    t_checkl(edit(), 0, "asks first");
    t_checkl(go(SC_ENTER), 0, "Save finds USER\\GPC taken");
    t_check(pe.prompt == PP_REPLACE && pe.edit == 1 && says(1, '!', "Replaces:", "USER\\GPC, your earlier copy"),
            "the replace warning, the edit still pending");
    t_checkl(go(SC_ESC), 0, "Cancel");
    t_check(pe.prompt == PP_NONE && pe.edit == 0 && pe.factory == 1, "the edit is dropped");
    edit();
    go(SC_ENTER);
    t_checkl(go(SC_ENTER), PA_SAVED, "Save replaces");
    t_check(pe.edit == 1 && pe.prompt == PP_NONE, "and the edit goes ahead");
    open_at("FACTORY", "GPC");
    focus_on(PF_NAME);
    clear_field();
    type("gpcx");
    focus_on(PF_SOUNDS);
    edit();
    t_check(pe.prompt == PP_FIRSTCOPY && says(1, ' ', "", "Save your copy, USER\\GPCX, first?"), "the copy is where the fields say");
    t_checkl(go(SC_ENTER), PA_SAVED, "copied");
    t_check(dos_is_file(USER_DIR "\\GPCX\\GPCX.RBG") && pe.edit == 1 && factory_ok(), "to USER\\GPCX, FACTORY never written");
    fresh();
    open_at("FACTORY", "GPC");
    profed_take(&pe, 0, &chosen);
    edit();
    t_check(pe.prompt == PP_FIRSTCOPY, "a change on ReBeep's profile still asks for the copy");
    go(SC_ENTER);
    t_checkl(load_disk("USER", "GPC"), 0, err);
    t_check(voice_is(0, &chosen) && pe.pr.sound[0].changed == 0, "the sound's change goes into the copy, saved");

    t_case("Ctrl+E on the player's profile: nothing else unsaved opens the editor");
    fresh();
    open_at("USER", "GPC2");
    t_checkl(edit(), PA_EDIT, "it opens now");
    t_check(pe.edit == 1 && pe.prompt == PP_NONE && profed_unsaved(&pe) == 0, "on the first sound, with nothing asked");
    pe.edit = 0;
    profed_take(&pe, 0, &chosen);
    t_checkl(edit(), PA_EDIT, "with only that sound changed it opens too");
    t_check(pe.edit == 1 && pe.pr.sound[0].changed == 1 && voice_held(0, &chosen) && !pe.saved,
            "its change is carried in, still unsaved, nothing written");
    pe.edit = 0;
    focus_on(PF_SOUNDS + 1);
    t_checkl(edit(), 0, "another sound changed: it asks");
    t_check(pe.prompt == PP_FIRSTSAVE && pe.btn == 0 && pe.edit == 2, "Save focused, Squeal pending");
    t_check(strcmp(profed_prompt_title(&pe), "Unsaved changes") == 0 && profed_buttons(&pe) == 2 &&
            strcmp(profed_button(&pe, 1), "Cancel") == 0, "its title and buttons: no Discard");
    t_check(pe.nsay == 2 && says(0, ' ', "", "\"Engine\" is not saved.") && says(1, ' ', "", "Save GPC2 first, then edit Squeal?"),
            "it names the one other sound, and the profile");
    t_checkl(go(SC_ESC), 0, "Cancel");
    t_check(pe.edit == 0 && pe.prompt == PP_NONE && pe.pr.sound[0].changed == 1 && !pe.saved, "drops the edit and writes nothing");
    edit();
    t_checkl(go(SC_ENTER), PA_SAVED, "Save saves the profile");
    t_check(pe.edit == 2 && profed_unsaved(&pe) == 0, "the edit is pending, nothing is left unsaved");
    t_checkl(load_disk("USER", "GPC2"), 0, err);
    t_check(voice_is(0, &chosen), "the other sound is on disk");

    t_case("Ctrl+E on the player's profile: a field, or several sounds, name the profile");
    fresh();
    open_at("USER", "GPC2");
    focus_on(PF_TITLE);
    type("!");
    focus_on(PF_SOUNDS);
    t_checkl(edit(), 0, "a changed field asks");
    t_check(pe.prompt == PP_FIRSTSAVE && says(0, ' ', "", "\"GPC2\" is not saved.") &&
            says(1, ' ', "", "Save GPC2 first, then edit Engine?"), "it names the profile");
    go(SC_ESC);
    profed_take(&pe, 1, &chosen);
    edit();
    t_check(pe.prompt == PP_FIRSTSAVE && says(0, ' ', "", "\"GPC2\" is not saved."), "a field and a sound: the profile");
    t_checkl(go(SC_ENTER), PA_SAVED, "Save");
    t_check(pe.edit == 1 && profed_unsaved(&pe) == 0, "the edit is pending");
    open_at("USER", "GPC2");
    focus_on(PF_NAME);
    type("y");
    focus_on(PF_SOUNDS);
    edit();
    t_checkl(go(SC_ENTER), 0, "a new Name goes on to Copy or move?");
    t_check(pe.prompt == PP_COPYMOVE && pe.edit == 1, "the edit still pending");
    t_checkl(go(SC_ESC), 0, "Cancel");
    t_check(pe.edit == 0 && pe.prompt == PP_NONE && !dos_is_dir(USER_DIR "\\GPC2Y"), "drops the edit, nothing written");
    edit();
    go(SC_ENTER);
    t_checkl(go(SC_ENTER), PA_SAVED, "Copy saves");
    t_check(pe.edit == 1 && dos_is_file(USER_DIR "\\GPC2Y\\GPC2Y.RBG") && strcmp(pe.from_name, "GPC2Y") == 0,
            "and the edit goes ahead on the copy");

    t_case("Ctrl+E: a refused or failed save drops the edit");
    fresh();
    open_at("USER", "GPC2");
    focus_on(PF_NAME);
    clear_field();
    focus_on(PF_SOUNDS);
    edit();
    t_checkl(go(SC_ENTER), 0, "a refused save");
    t_check(pe.edit == 0 && pe.prompt == PP_NONE && pe.msgRole == R_WARNING && has("Name"), "drops it, with the reason");
    open_at("USER", "GPC2");
    focus_on(PF_TITLE);
    type("!");
    focus_on(PF_SOUNDS);
    put_text(USER_DIR "\\GPC2\\GPC2.$$$", "in the way");
    _dos_setfileattr(USER_DIR "\\GPC2\\GPC2.$$$", _A_RDONLY);
    edit();
    t_checkl(go(SC_ENTER), 0, "a failed write");
    t_check(pe.edit == 0 && pe.prompt == PP_NONE && pe.msgRole == R_WARNING && profed_unsaved(&pe) == 1, "drops it, the change kept");
    _dos_setfileattr(USER_DIR "\\GPC2\\GPC2.$$$", _A_NORMAL);

    t_case("Ctrl+E: the prompts' lines at their limit are said whole and drawn inside the frame");
    fresh();
    profile(PROFS "\\HEXXHEXX", "GPCGPC00", "Long names", 0, 6);
    open_at("HEXXHEXX", "GPCGPC00");
    _fstrcpy(pe.pr.sound[0].name, "Fourteen chars");
    focus_on(PF_TITLE);
    type("!");
    focus_on(PF_SOUNDS);
    edit();
    t_check(pe.prompt == PP_FIRSTSAVE && says(0, ' ', "", "\"GPCGPC00\" is not saved.") &&
            says(1, ' ', "", "Save GPCGPC00 first, then edit Fourteen chars?"), "whole");
    video_fill(0, 0, VIDEO_COLS, VIDEO_ROWS, ' ', 0x07);
    prompt_draw(&pe);
    r = last_bar(10);
    t_check(r > 0 && r + 1 < VIDEO_COLS && last_bar(9) == r && last_bar(11) == r, "the frame is whole beside each line");
    for (i = 0; i < pe.nsay; i++) {
        int at = find_on_row(10 + i, pe.say[i].value);

        t_check(at >= 0 && at + (int)strlen(pe.say[i].value) < r, "a line is drawn whole, inside the frame");
    }
    i = find_on_row(13, "ancel");
    t_check(i >= 0 && prompt_hit(&pe, i, 13) == 1 && prompt_hit(&pe, r, 10) == 2 && prompt_hit(&pe, r + 1, 10) == -1,
            "Cancel's button and the window's edge are where they are drawn");
    go(SC_ESC);
    open_at("FACTORY", "GPC");
    focus_on(PF_SOUNDS);
    edit();
    video_fill(0, 0, VIDEO_COLS, VIDEO_ROWS, ' ', 0x07);
    prompt_draw(&pe);
    t_check(find_on_row(10, "The patch editor changes only your own profiles.") > 0 &&
            find_on_row(11, "Save your copy, USER\\GPC, first?") > 0 && find_on_row(8, " Save your copy first ") > 0,
            "ReBeep's: the lines and the title are drawn");
    go(SC_ESC);

    t_case("the mouse: fields, arrows, sounds, and a prompt's buttons");
    fresh();
    open_at("USER", "GPC2");
    {
        ProfHit h;

        h.n = 0;
        h.kind = PH_NAME;
        t_check(profed_press(&pe, &h) == PA_NONE && pe.focus == PF_NAME, "Name");
        h.kind = PH_TITLE;
        profed_press(&pe, &h);
        t_checkl(pe.focus, PF_TITLE, "Title");
        h.kind = PH_FOLDER;
        profed_press(&pe, &h);
        t_checkl(pe.focus, PF_FOLDER, "Folder");
        h.kind = PH_FOLDER_NEXT;
        profed_press(&pe, &h);
        t_check(strcmp(pe.pr.folder, "EMPTY") == 0 && pe.focus == PF_FOLDER, "the right arrow steps it");
        h.kind = PH_FOLDER_PREV;
        profed_press(&pe, &h);
        t_check(strcmp(pe.pr.folder, "USER") == 0 && pe.changed == 0, "the left arrow steps it back");
        h.kind = PH_SOUND;
        h.n = 1;
        profed_press(&pe, &h);
        t_checkl(pe.focus, PF_SOUNDS + 1, "a sound");
        h.n = 7;
        profed_press(&pe, &h);
        t_checkl(pe.focus, PF_SOUNDS + 1, "a sound that is not there");
        h.kind = PH_NONE;
        profed_press(&pe, &h);
        h.kind = PH_BUTTON;
        t_checkl(profed_press(&pe, &h), PA_NONE, "a button with no prompt");
        focus_on(PF_NAME);
        type("z");
        save();
        h.kind = PH_BUTTON;
        h.n = 1;
        t_checkl(profed_press(&pe, &h), PA_PICK + 1, "a button of the prompt");
        h.n = 3;
        t_checkl(profed_press(&pe, &h), PA_NONE, "a button that is not there");
        h.kind = PH_OUT;
        t_checkl(profed_press(&pe, &h), PA_PICK + 2, "outside the window is Cancel");
        h.kind = PH_NAME;
        t_checkl(profed_press(&pe, &h), PA_NONE, "the screen under the prompt does not answer");
        t_checkl(pe.focus, PF_NAME, "whatever it is");
        perform(PA_PICK + 2);
        t_check(pe.prompt == PP_NONE && pe.msg[0] == '\0', "Cancel");
    }

    t_case("the help: F1 opens it, F1 or Esc closes it, nothing else moves");
    open_at("USER", "GPC2");
    t_checkl(go(SC_F1), 0, "F1");
    t_checkl(pe.help, 1, "opens");
    go(SC_UP);
    t_check(pe.focus == PF_SOUNDS && press(SC_ESC) == PA_NONE && pe.help == 0, "Esc closes it and does not leave");
    go(SC_F1);
    press(SC_F1);
    t_checkl(pe.help, 0, "F1 closes it");
    go(SC_F1);
    press(SC_Z);
    press(SC_SPACE);
    t_check(pe.help == 1 && pe.changed == 0 && pe.focus == PF_SOUNDS, "other keys do nothing");

    t_case("every Profiles and Profile binding is documented by a help row");
    for (i = 0; i < key_count; i++) {
        char what[40];

        if (key_table[i].ctx == K_PROFILES) {
            sprintf(what, "Profiles binding %d (scan %02X)", key_table[i].id, key_table[i].scan);
            t_check(documented(HELP_PROFILES, HELP_PROFILES_COUNT, key_table[i].id), what);
        } else if (key_table[i].ctx == K_PROFILE) {
            sprintf(what, "Profile binding %d (scan %02X)", key_table[i].id, key_table[i].scan);
            t_check(documented(HELP_PROFILE, HELP_PROFILE_COUNT, key_table[i].id), what);
        }
    }
    t_check(key_lookup(K_PROFILE, SC_E, MOD_CTRL) == KID_EDIT && key_lookup(K_PROFILE, SC_SPACE, 0) == KID_PLAY &&
            key_lookup(K_PROFILE, SC_E, 0) == 0 && key_lookup(K_PROFILES, SC_F1, 0) == KID_HELP && key_lookup(K_PROFILE, SC_F1, 0) == KID_HELP,
            "Ctrl+E, Space and F1");
    t_check(key_lookup(K_PROFILES, SC_SPACE, 0) == 0 && key_lookup(K_PROFILES, 0x48 | KBD_EXT, 0) == KID_UP && key_lookup(K_PROFILES, 0x47, 0) == KID_HOME,
            "the list has no Space, and Home");
    t_check(HELP_PROFILES_COUNT > 0 && HELP_PROFILE_COUNT > 0, "both tables are there");

    prof_free(&chk);
    prof_free(&pe.pr);
    plib_free(&pl);
    log_close();
    wipe_tree(TREE);
    remove("PEDTREE.LOG");
    return t_done();
}
