/* The editor's logic without drawing: value ranges and wrap, the Waveform limit by chip, the 4-OP variant made from a
   2-OP voice, undo coalescing, Random and Mutate with the note they play, the piano and its releases, the patch's octave
   on Ctrl+Up and Ctrl+Down, the keys through the key table, a bar's mouse values, and PgUp/PgDn and Ctrl+PgUp/PgDn
   across banks. On a profile's sound: the top row's fields, the baseline and dirty rules, PgUp and PgDn with Save,
   Discard and Cancel, Ctrl+S writing only the sound's file, Esc back to the Profile screen, the bank keys doing nothing. */
#include <dos.h>
#include <stdio.h>
#include <string.h>

#include "testlib.h"
#include "../../src/studio/dice.h"
#include "../../src/studio/dos.h"
#include "../../src/studio/editor.h"
#include "../../src/studio/kbd.h"
#include "../../src/studio/keys.h"
#include "../../src/studio/library.h"
#include "../../src/studio/log.h"
#include "../../src/studio/opl.h"
#include "../../src/studio/patch.h"
#include "../../src/studio/profed.h"
#include "../../src/studio/proflib.h"
#include "../../src/studio/roles.h"
#include "../../src/studio/screens.h"

#define PROG "\\EDTREE\\PROG\\"
#define USER_GPC2 "EDTREE\\PROG\\PROFILES\\USER\\GPC2"
#define FACTORY_GPC "EDTREE\\PROG\\FACTORY\\PROFILES\\GPC"
#define SCAN_ESC 0x01
#define SCAN_S 0x1F

static Editor e;
static Patch base;
static Library lib;
static ProfLib plb;
static ProfEd pe;
static Patch disk;
static Patch taken;
static char perr[80];
static char text_a[PATCH_FILE_MAX + 1];
static char text_b[PATCH_FILE_MAX + 1];
static int nfiles;
static long na, nb;
static unsigned char shadow[512];
static int keyons;   /* writes that set a key-on bit */
static int keyoffs;  /* writes to a key register that clear it */
static int writes;

static void sink(unsigned reg, unsigned char val)
{
    unsigned lo = reg & 0xFF;

    shadow[reg] = val;
    writes++;
    if (lo >= 0xB0 && lo <= 0xB8) {
        if (val & 0x20) keyons++;
        else keyoffs++;
    }
}

static void fresh_chip(int chip)
{
    memset(shadow, 0, sizeof shadow);
    keyons = 0;
    keyoffs = 0;
    writes = 0;
    opl_sink = sink;
    opl_init(chip);
}

/* A recognisable 2-OP patch: every operator value is its row number plus the operator, within the range. */
static void make_base(int conn)
{
    int k;
    int row;

    memset(&base, 0, sizeof base);
    strcpy(base.name, "BASE");
    base.octave = 4;
    base.v2.conn = (unsigned char)conn;
    base.v2.fb = 3;
    for (k = 0; k < 2; k++) {
        for (row = 0; row < P_COUNT; row++) base.v2.op[k].v[row] = (unsigned char)((row + k + 1) % (P_MAX[row] + 1));
    }
}

static void open_base(int chip, int conn)
{
    make_base(conn);
    editor_open(&e, &base, chip, 1, 3);
}

static int fk_value(int row)
{
    return e.p.v2.op[e.cur].v[row];
}

/* Walks the focused row from one end of its range to the other with Left and Right; returns the lowest and highest
   value reached. */
static void sweep(int row, int *lo, int *hi)
{
    int i;

    e.fk = row;
    for (i = 0; i < 70; i++) editor_change(&e, -1, 0);
    *lo = fk_value(row);
    for (i = 0; i < 70; i++) editor_change(&e, 1, 0);
    *hi = fk_value(row);
}

static void put_patch(const char *file, int conn)
{
    memset(&base, 0, sizeof base);
    base.octave = 4;
    base.v2.conn = (unsigned char)conn;
    base.v2.op[0].v[P_AR] = 15;
    base.v2.op[1].v[P_OL] = 63;
    patch_write(file, &base);
}

static int op_equal(const Op *a, const Op *b)
{
    return memcmp(a, b, sizeof *a) == 0;
}

static int is_silent(const Op *o, const Op *like)
{
    Op want = *like;

    want.v[P_AR] = 0;
    want.v[P_OL] = 0;
    return op_equal(o, &want);
}

#define SC_F11 0x57
#define SC_F12 0x58
#define SC_CTRL 0x1D
#define SC_Z 0x2C
#define SC_V 0x2F   /* piano key 5 */
#define KEY_UP (0x48 | KBD_EXT)
#define KEY_DOWN (0x50 | KBD_EXT)
#define KEY_PGUP (0x49 | KBD_EXT)
#define KEY_PGDN (0x51 | KBD_EXT)

/* The same patch with its 4-OP variant (FM-AM, operators 3 and 4 copies of 1 and 2), the 4-OP shown. */
static void open_base4(void)
{
    make_base(0);
    base.v4 = base.v2;
    base.v4.conn = 2;
    base.v4.op[2] = base.v2.op[0];
    base.v4.op[3] = base.v2.op[1];
    base.has4 = 1;
    editor_open(&e, &base, 3, 1, 3);
}

/* A key with Ctrl held, make and break: returns what the make said. */
static int ctrl_key(unsigned event)
{
    int act;

    editor_event(&e, SC_CTRL);
    act = editor_event(&e, event);
    editor_event(&e, event | KBD_BREAK);
    editor_event(&e, SC_CTRL | KBD_BREAK);
    return act;
}

/* F12 (Random) goes down, or F11 (Mutate) when `mutate` is set. */
static void dice_down(int mutate)
{
    editor_event(&e, mutate ? SC_F11 : SC_F12);
}

static void dice_up(int mutate)
{
    editor_event(&e, (mutate ? SC_F11 : SC_F12) | KBD_BREAK);
}

static void ctrl_z(void)
{
    editor_event(&e, SC_CTRL);
    editor_event(&e, SC_Z);
    editor_event(&e, SC_Z | KBD_BREAK);
    editor_event(&e, SC_CTRL | KBD_BREAK);
}

/* The variant the editor shows, in `p`. */
static const Voice *shown_in(const Patch *p)
{
    return e.n == 4 ? &p->v4 : &p->v2;
}

/* How many bytes of the variant shown differ from `was`. */
static int shown_bytes_changed(const Patch *was)
{
    const unsigned char *a = (const unsigned char *)shown_in(&e.p);
    const unsigned char *b = (const unsigned char *)shown_in(was);
    int n = 0;
    int i;

    for (i = 0; i < (int)sizeof(Voice); i++) n += a[i] != b[i];
    return n;
}

/* The other variant, Octave and the name are as `was` had them. */
static int rest_untouched(const Patch *was)
{
    const Voice *a = e.n == 4 ? &e.p.v2 : &e.p.v4;
    const Voice *b = e.n == 4 ? &was->v2 : &was->v4;

    return memcmp(a, b, sizeof *a) == 0 && e.p.has4 == was->has4 && e.p.octave == was->octave &&
           strcmp(e.p.name, was->name) == 0;
}

static void dice_variant(int variant)
{
    char name[64];
    Patch was;

    fresh_chip(3);
    if (variant == 4) open_base4();
    else open_base(3, 0);

    sprintf(name, "F12 on the %d-OP variant: one undo step", variant);
    t_case(name);
    was = e.p;
    dice_down(0);
    t_checkl(e.n, variant, "the variant shown stays");
    t_check(memcmp(shown_in(&e.p), shown_in(&was), sizeof(Voice)) != 0, "the voice shown is another one");
    t_check(rest_untouched(&was), "the other variant, Octave and name are untouched");
    t_checkl(e.dirty, 1, "an unsaved edit");
    t_check(strcmp(e.msg, "Random. Ctrl+Z to go back") == 0, "the message says so");
    dice_up(0);
    ctrl_z();
    t_check(memcmp(&e.p, &was, sizeof was) == 0, "Ctrl+Z puts the patch back byte for byte");
    t_check(strcmp(e.msg, "Undo") == 0, "and it was the one step");
    editor_redo(&e);
    t_check(memcmp(shown_in(&e.p), shown_in(&was), sizeof(Voice)) != 0, "Ctrl+Y brings the roll back");

    sprintf(name, "F11 on the %d-OP variant: one undo step", variant);
    t_case(name);
    was = e.p;
    dice_down(1);
    t_check(strcmp(e.msg, "Mutated. Ctrl+Z to go back") == 0, "the message says so");
    t_check(shown_bytes_changed(&was) >= 1 && shown_bytes_changed(&was) <= 4, "one to four values changed");
    t_checkl(shown_in(&e.p)->conn, shown_in(&was)->conn, "the connection is the same");
    t_check(rest_untouched(&was), "the other variant, Octave and name are untouched");
    dice_up(1);
    ctrl_z();
    t_check(memcmp(&e.p, &was, sizeof was) == 0, "Ctrl+Z puts the patch back byte for byte");
}

/* Runs before any case plays a piano key: the last key starts as key 12. */
static void dice_cases(void)
{
    Patch was;
    Patch then;
    int wave_max = 0;
    int i;

    dice_seed(4242);
    t_case("F12 and F11 are Random and Mutate");
    t_checkl(key_lookup(K_SYNTH, SC_F12, 0), KID_RANDOM, "F12");
    t_checkl(key_lookup(K_SYNTH, SC_F11, 0), KID_MUTATE, "F11");
    t_checkl(key_lookup(K_SYNTH, SC_F12, MOD_CTRL), 0, "Ctrl+F12 is nothing: 86Box keeps it for Ctrl+Alt+Del");
    t_checkl(key_lookup(K_SYNTH, SC_F12, MOD_SHIFT), 0, "Shift+F12 is nothing");

    dice_variant(2);
    dice_variant(4);

    t_case("a typematic repeat of F12 or F11 rolls nothing");
    fresh_chip(3);
    open_base(3, 0);
    was = e.p;
    dice_down(0);
    then = e.p;
    editor_event(&e, SC_F12);
    editor_event(&e, SC_F12);
    t_check(memcmp(&e.p, &then, sizeof then) == 0, "the repeats leave the voice as the press made it");
    t_check(strcmp(e.msg, "Random. Ctrl+Z to go back") == 0, "and keep the message");
    t_checkl(e.nheld, 1, "and add no key");
    dice_up(0);
    dice_down(1);
    then = e.p;
    editor_event(&e, SC_F11);
    t_check(memcmp(&e.p, &then, sizeof then) == 0 && strcmp(e.msg, "Mutated. Ctrl+Z to go back") == 0, "F11 too");
    dice_up(1);
    ctrl_z();
    ctrl_z();
    t_check(memcmp(&e.p, &was, sizeof was) == 0, "each press was one undo step: two undos are the start");

    t_case("the press holds the last key played, F12 up releases it");
    fresh_chip(3);
    open_base(3, 0);
    keyons = 0;
    dice_down(0);
    t_check(e.nheld == 1 && e.held[0] == 12, "key 12 is lit before any other was played");
    t_check(keyons >= 1, "and sounds");
    keyoffs = 0;
    dice_up(0);
    t_check(e.nheld == 0 && keyoffs >= 1, "F12 up releases it");
    editor_event(&e, SC_V);
    editor_event(&e, SC_V | KBD_BREAK);
    dice_down(0);
    t_check(e.nheld == 1 && e.held[0] == 5, "after playing key 5, F12 plays key 5");
    dice_up(0);
    open_base(3, 0);
    dice_down(1);
    t_check(e.nheld == 1 && e.held[0] == 5, "the key is remembered across a patch switch, and F11 plays it too");
    dice_up(1);
    t_checkl(e.nheld, 0, "F11 up releases it");
    dice_down(0);
    dice_down(1);
    t_check(e.nheld == 1 && e.held[0] == 5, "F11 while F12 holds the note adds no second entry");
    dice_up(1);
    t_checkl(e.nheld, 1, "F11 up while F12 is still down keeps the note");
    dice_up(0);
    t_checkl(e.nheld, 0, "the last of the two keys up ends it");
    dice_down(1);
    dice_down(0);
    dice_up(1);
    t_checkl(e.nheld, 1, "F12 down then F11 up: the note goes on");
    dice_up(0);
    t_checkl(e.nheld, 0, "until F12 is up too");
    dice_down(0);
    editor_release(&e);
    dice_down(1);
    dice_up(0);
    t_checkl(e.nheld, 1, "a note F11 started after a release is kept while F11 is down");
    dice_up(1);
    t_checkl(e.nheld, 0, "and ends with it");

    t_case("a key the piano holds stays the piano's");
    editor_event(&e, SC_V);
    keyons = 0;
    keyoffs = 0;
    dice_down(0);
    t_check(e.nheld == 1 && e.held[0] == 5, "F12 adds no second entry");
    t_check(keyons >= 1 && keyoffs >= 1, "the note is keyed again");
    dice_up(0);
    t_checkl(e.nheld, 1, "F12 up does not release it");
    editor_event(&e, SC_V | KBD_BREAK);
    t_checkl(e.nheld, 0, "the piano's break does");
    dice_down(0);
    editor_event(&e, SC_V);
    editor_event(&e, SC_V | KBD_BREAK);
    t_checkl(e.nheld, 0, "the piano can release the key F12 holds");
    editor_event(&e, SC_V);
    keyoffs = 0;
    dice_up(0);
    t_check(e.nheld == 1 && keyoffs == 0, "and F12 up leaves it when the piano took it again");
    editor_event(&e, SC_V | KBD_BREAK);

    t_case("the Save dialog and the help ignore both keys");
    open_base(3, 0);
    e.dialog = 1;
    editor_msg(&e, "keep", R_TEXT);
    was = e.p;
    dice_down(0);
    dice_up(0);
    dice_down(1);
    dice_up(1);
    t_check(memcmp(&e.p, &was, sizeof was) == 0 && e.nheld == 0 && e.dirty == 0, "the dialog: nothing happens");
    t_check(strcmp(e.msg, "keep") == 0, "and the message stays");
    open_base(3, 0);
    editor_help(&e, 1);
    dice_down(0);
    dice_up(0);
    dice_down(1);
    dice_up(1);
    t_check(memcmp(&e.p, &base, sizeof base) == 0 && e.nheld == 0 && e.help == 1, "the help: nothing happens");

    t_case("without a chip the voice changes and the note cannot play");
    open_base(0, 0);
    was = e.p;
    dice_down(0);
    t_check(memcmp(&e.p.v2, &was.v2, sizeof was.v2) != 0 && e.dirty == 1, "the voice changed");
    t_check(strstr(e.msg, "cannot play") != NULL, "the message says it cannot play");
    dice_up(0);
    t_checkl(e.nheld, 0, "F12 up still releases the lit key");

    t_case("an OPL2 rolls Waveform up to 3 only, an OPL3 higher");
    fresh_chip(2);
    open_base(2, 0);
    for (i = 0; i < 150; i++) {
        dice_down(0);
        dice_up(0);
        if (e.p.v2.op[0].v[P_WAVE] > wave_max) wave_max = e.p.v2.op[0].v[P_WAVE];
        if (e.p.v2.op[1].v[P_WAVE] > wave_max) wave_max = e.p.v2.op[1].v[P_WAVE];
        dice_down(1);
        dice_up(1);
        if (e.p.v2.op[0].v[P_WAVE] > wave_max) wave_max = e.p.v2.op[0].v[P_WAVE];
        if (e.p.v2.op[1].v[P_WAVE] > wave_max) wave_max = e.p.v2.op[1].v[P_WAVE];
    }
    t_checkl(wave_max, 3, "an OPL2 reaches Waveform 3 and no further, through Random and Mutate");
    fresh_chip(3);
    open_base(3, 0);
    wave_max = 0;
    for (i = 0; i < 150; i++) {
        dice_down(0);
        dice_up(0);
        if (e.p.v2.op[0].v[P_WAVE] > wave_max) wave_max = e.p.v2.op[0].v[P_WAVE];
        if (e.p.v2.op[1].v[P_WAVE] > wave_max) wave_max = e.p.v2.op[1].v[P_WAVE];
    }
    t_check(wave_max > 3 && wave_max <= 7, "an OPL3 goes past 3");
}

static void count_name(const char *name, void *arg)
{
    (void)name;
    (void)arg;
    nfiles++;
}

static int count_in(const char *spec)
{
    nfiles = 0;
    dos_each(spec, 0, count_name, NULL);
    return nfiles;
}

/* A voice with Attack Rate `ar` as the file `file`. */
static void put_voice(const char *file, int ar)
{
    memset(&taken, 0, sizeof taken);
    taken.octave = 4;
    taken.v2.op[0].v[P_AR] = (unsigned char)ar;
    taken.v2.op[1].v[P_OL] = 63;
    patch_write(file, &taken);
}

static void put_rbg(const char *file)
{
    static const char body[] =
        "[PROFILE]\r\nFORMAT=1\r\nNAME=Grand Prix\r\nDEFAULT=ENGINE\r\n"
        "[RULE]\r\nSTEP=NOTE\r\nPATCH=SQUEAL\r\n[RULE]\r\nSTEP=NOTE\r\nPATCH=SIREN\r\n"
        "[SOUND]\r\nPATCH=ENGINE\r\nNAME=Engine\r\n[SOUND]\r\nPATCH=SQUEAL\r\nNAME=Squeal\r\n[SOUND]\r\nPATCH=SIREN\r\nNAME=Siren\r\n";
    FILE *f = fopen(file, "wb");

    if (f != NULL) {
        fputs(body, f);
        fclose(f);
    }
}

/* The player's profile USER\GPC2 (three sounds, Attack Rates 10, 11 and 12) and ReBeep's GPC as the files hold them, opened
   with the first sound selected. */
static void fresh_profile(void)
{
    dos_make_dir(USER_GPC2);
    dos_make_dir(FACTORY_GPC);
    put_rbg(USER_GPC2 "\\GPC2.RBG");
    put_voice(USER_GPC2 "\\ENGINE.RBP", 10);
    put_voice(USER_GPC2 "\\SQUEAL.RBP", 11);
    put_voice(USER_GPC2 "\\SIREN.RBP", 12);
    put_rbg(FACTORY_GPC "\\GPC.RBG");
    put_voice(FACTORY_GPC "\\ENGINE.RBP", 10);
    put_voice(FACTORY_GPC "\\SQUEAL.RBP", 11);
    put_voice(FACTORY_GPC "\\SIREN.RBP", 12);
    plib_open(&plb, PROG, NULL);
    profed_open(&pe, &plb, plib_find(&plb, "USER", "GPC2"), perr, sizeof perr);
}

/* Is the file `file` the patch `p`? */
static int file_is(const char *file, const Patch *p)
{
    return patch_read(file, &disk, perr, sizeof perr) == 0 && patch_equal(&disk, p);
}

/* Is the profile's own copy of sound `n` the patch `p`? */
static int held_is(int n, const Patch *p)
{
    _fmemcpy(&disk, &pe.pr.sound[n].voice, sizeof disk);
    return patch_equal(&disk, p);
}

/* A key down and up through editor_event and editor_act, with Ctrl held when `ctrl` is set: what editor_act returned. */
static int press_key(unsigned ctrl, unsigned scan)
{
    int r;

    if (ctrl) editor_event(&e, SC_CTRL);
    r = editor_act(&e, NULL, editor_event(&e, scan), perr, sizeof perr);
    editor_event(&e, scan | KBD_BREAK);
    if (ctrl) editor_event(&e, SC_CTRL | KBD_BREAK);
    return r;
}

/* Changes the sound's Decay Rate one step: an unsaved edit. */
static void tweak(void)
{
    e.fk = P_DR;
    editor_change(&e, 1, 0);
}

int main(void)
{
    int lo;
    int hi;
    int row;
    int ok;
    int i;
    char err[80];
    SynthHit hit;
    int x;

    t_case("init");
    t_checkl(editor_init(), 0, "undo history allocates");
    fresh_chip(3);

    t_case("each parameter row stays within its range");
    open_base(3, 0);
    ok = 1;
    for (row = 0; row < P_COUNT; row++) {
        sweep(row, &lo, &hi);
        if (row == P_WAVE) ok = ok && lo == 0 && hi == 7;
        else if (row == P_TREM || row == P_VIB || row == P_SUS || row == P_KSR) ok = ok && lo == 0 && hi == 1;
        else ok = ok && lo == 0 && hi == P_MAX[row];
    }
    t_check(ok, "0 to the row's maximum, Waveform to 7 on an OPL3, switches 0 and 1");

    t_case("a switch takes Left as Off and Right as On");
    e.fk = P_TREM;
    editor_change(&e, -1, 0);
    editor_change(&e, -1, 0);
    t_checkl(fk_value(P_TREM), 0, "Left twice stays Off");
    editor_change(&e, 1, 0);
    editor_change(&e, 1, 0);
    t_checkl(fk_value(P_TREM), 1, "Right twice stays On");

    t_case("Waveform stops at 3 on an OPL2 and a higher value is never raised");
    fresh_chip(2);
    open_base(2, 0);
    sweep(P_WAVE, &lo, &hi);
    t_checkl(hi, 3, "up to 3 on an OPL2");
    e.p.v2.op[0].v[P_WAVE] = 5;
    editor_change(&e, 1, 0);
    t_checkl(fk_value(P_WAVE), 5, "5 stays 5 on Right");
    editor_change(&e, -1, 0);
    t_checkl(fk_value(P_WAVE), 4, "Left steps down");
    fresh_chip(3);

    t_case("Connection wraps, Feedback and Octave stop");
    open_base(3, 0);
    e.fk = F_CONN;
    editor_change(&e, -1, 0);
    t_checkl(e.p.v2.conn, 1, "2-OP: FM wraps to AM");
    editor_change(&e, 1, 0);
    t_checkl(e.p.v2.conn, 0, "AM wraps to FM");
    e.p.has4 = 1;
    e.p.v4.conn = 0;
    e.n = 4;
    editor_change(&e, -1, 0);
    t_checkl(e.p.v4.conn, 3, "4-OP: FM-FM wraps to AM-AM");
    editor_change(&e, 1, 0);
    t_checkl(e.p.v4.conn, 0, "AM-AM wraps to FM-FM");
    e.n = 2;
    e.fk = F_FB;
    for (i = 0; i < 20; i++) editor_change(&e, 1, 0);
    t_checkl(e.p.v2.fb, 7, "Feedback tops out at 7");
    for (i = 0; i < 20; i++) editor_change(&e, -1, 0);
    t_checkl(e.p.v2.fb, 0, "and bottoms out at 0");
    e.fk = F_OCTAVE;
    for (i = 0; i < 20; i++) editor_change(&e, 1, 0);
    t_checkl(e.p.octave, 7, "Octave tops out at 7");
    for (i = 0; i < 20; i++) editor_change(&e, -1, 0);
    t_checkl(e.p.octave, 0, "and bottoms out at 0");

    t_case("a change marks the patch dirty and reprograms the voice; no change does neither");
    open_base(3, 0);
    t_checkl(e.dirty, 0, "a fresh patch is clean");
    e.fk = P_OL;
    e.cur = 1;
    e.p.v2.op[1].v[P_OL] = P_MAX[P_OL];
    fresh_chip(3);
    editor_change(&e, 1, 0);
    t_checkl(e.dirty, 0, "Right at the maximum changes nothing");
    editor_change(&e, -1, 0);
    t_checkl(e.dirty, 1, "Left does");
    t_check(writes > 0, "the registers were written");

    t_case("a 2-OP FM voice becomes FM-AM");
    open_base(3, 0);
    e.fk = F_VARIANT;
    editor_change(&e, 1, 0);
    t_checkl(e.n, 4, "4-OP shown");
    t_checkl(e.p.has4, 1, "the patch has the variant");
    t_checkl(e.p.v4.conn, 2, "FM-AM");
    t_checkl(e.p.v4.fb, 3, "feedback copied");
    t_check(op_equal(&e.p.v4.op[0], &base.v2.op[0]) && op_equal(&e.p.v4.op[1], &base.v2.op[1]), "operators 1 and 2 copied");
    t_check(is_silent(&e.p.v4.op[2], &base.v2.op[0]) && is_silent(&e.p.v4.op[3], &base.v2.op[1]),
            "operators 3 and 4 are copies with Attack Rate 0 and Output Level 0");
    t_check(strcmp(e.msg, "New 4-OP variant from 2-OP") == 0, "the message says so");
    t_checkl(e.dirty, 1, "the patch is dirty");
    editor_change(&e, 1, 0);
    t_checkl(e.n, 2, "Right again shows 2-OP");
    editor_change(&e, 1, 0);
    t_check(e.n == 4 && e.p.v4.conn == 2, "and 4-OP again keeps the variant");

    t_case("a 2-OP AM voice becomes AM-AM");
    open_base(3, 1);
    e.fk = F_VARIANT;
    editor_change(&e, -1, 0);
    t_checkl(e.p.v4.conn, 3, "AM-AM");
    t_check(op_equal(&e.p.v4.op[0], &base.v2.op[0]), "operator 1 copied");
    t_check(op_equal(&e.p.v4.op[3], &base.v2.op[1]), "operator 2 copied into operator 4");
    t_check(is_silent(&e.p.v4.op[1], &base.v2.op[0]) && is_silent(&e.p.v4.op[2], &base.v2.op[1]), "operators 2 and 3 silent");

    t_case("the variant is one undoable edit");
    editor_undo(&e);
    t_checkl(e.p.has4, 0, "undo removes the variant");
    t_checkl(e.n, 2, "and shows 2-OP");
    t_checkl(e.dirty, 0, "and the patch is clean again");
    editor_redo(&e);
    t_check(e.p.has4 == 1 && e.p.v4.conn == 3, "redo brings it back");
    t_checkl(e.dirty, 1, "unsaved");

    t_case("undo back to the opened patch clears the unsaved mark");
    open_base(3, 0);
    e.fk = P_DR;
    editor_change(&e, 1, 0);
    editor_change(&e, 1, 0);
    editor_undo(&e);
    t_checkl(e.dirty, 1, "one of two changes undone: still unsaved");
    editor_undo(&e);
    t_checkl(e.dirty, 0, "undo to the opened patch is clean");
    editor_redo(&e);
    t_checkl(e.dirty, 1, "redo is unsaved again");

    t_case("a held key is one undo step, separate presses are separate steps");
    open_base(3, 0);
    e.fk = P_DR;
    e.cur = 0;
    e.p.v2.op[0].v[P_DR] = 0;
    editor_change(&e, 1, 0);
    for (i = 0; i < 4; i++) editor_change(&e, 1, 1);
    t_checkl(fk_value(P_DR), 5, "five steps up");
    editor_undo(&e);
    t_checkl(fk_value(P_DR), 0, "one undo returns the whole sweep");
    t_check(strcmp(e.msg, "Undo") == 0, "the message says Undo");
    editor_redo(&e);
    t_checkl(fk_value(P_DR), 5, "redo restores the exact value");
    t_check(strcmp(e.msg, "Redo") == 0, "the message says Redo");
    editor_change(&e, 1, 0);
    editor_change(&e, 1, 0);
    editor_undo(&e);
    t_checkl(fk_value(P_DR), 6, "two presses undo one at a time");
    editor_change(&e, 1, 1);
    editor_move(&e, 1);
    editor_move(&e, -1);
    editor_change(&e, 1, 1);
    t_checkl(fk_value(P_DR), 8, "7, then 8 after the focus went and came back");
    editor_undo(&e);
    t_checkl(fk_value(P_DR), 7, "moving focus ends a held-key step");

    t_case("nothing to undo or redo");
    open_base(3, 0);
    editor_undo(&e);
    t_check(strcmp(e.msg, "Nothing to undo") == 0, "undo says so");
    editor_redo(&e);
    t_check(strcmp(e.msg, "Nothing to redo") == 0, "redo says so");

    t_case("Up and Down walk the rows in order");
    open_base(3, 0);
    e.fk = F_VARIANT;
    editor_move(&e, 1);
    t_checkl(e.fk, F_OCTAVE, "variant, then octave");
    editor_move(&e, 1);
    t_checkl(e.fk, F_CONN, "connection");
    editor_move(&e, 1);
    t_checkl(e.fk, F_FB, "feedback");
    editor_move(&e, 1);
    t_checkl(e.fk, P_AR, "then the parameters");
    for (i = 0; i < 20; i++) editor_move(&e, 1);
    t_checkl(e.fk, P_KSR, "the last parameter row is the end");
    for (i = 0; i < 30; i++) editor_move(&e, -1);
    t_checkl(e.fk, F_VARIANT, "Variant is the top");
    editor_event(&e, 0x48 | KBD_EXT);
    t_checkl(e.fk, F_VARIANT, "and Up from it stops there");

    t_case("operators: Alt digits, Tab and the 2-OP limit");
    open_base(3, 0);
    editor_op(&e, 1);
    t_checkl(e.cur, 1, "operator 2");
    editor_op(&e, 3);
    t_checkl(e.cur, 1, "operator 4 does not exist at 2-OP");
    e.fk = F_FB;
    editor_op(&e, 0);
    t_checkl(e.fk, e.lastP, "a non-parameter focus moves to the last parameter row");

    dice_cases();

    t_case("the piano: a key lights and sounds, a repeat is ignored, release stops it");
    fresh_chip(3);
    open_base(3, 0);
    keyons = 0;
    editor_key_down(&e, 0);
    editor_key_down(&e, 0);
    t_checkl(e.nheld, 1, "a typematic make does not add a second key");
    t_checkl(keyons, 1, "and does not retrigger the note");
    editor_key_down(&e, 28);
    editor_key_down(&e, 7);
    t_check(e.nheld == 3 && e.held[0] == 0 && e.held[1] == 7 && e.held[2] == 28, "held keys are kept ascending");
    keyoffs = 0;
    editor_key_up(&e, 7);
    t_check(e.nheld == 2 && keyoffs == 1, "a break releases the note");
    editor_key_up(&e, 7);
    t_checkl(keyoffs, 1, "a break for a key not down does nothing");

    t_case("every held note is released on a pop-up");
    editor_key_down(&e, 3);
    editor_key_down(&e, 4);
    keyoffs = 0;
    editor_release(&e);
    t_check(e.nheld == 0 && keyoffs >= 2, "release stops every note");

    t_case("Ctrl+Up and Ctrl+Down change the patch's octave: an edit, one undo step, clamped");
    fresh_chip(3);
    open_base(3, 0);
    e.fk = P_DR;
    e.mods = 0;
    t_checkl(ctrl_key(KEY_UP), EA_NONE, "Ctrl+Up asks nothing of the main loop");
    t_checkl(e.p.octave, 5, "Ctrl+Up raises the octave");
    t_check(e.dirty == 1 && strcmp(e.msg, "Octave 5") == 0, "an unsaved edit, and the message says Octave 5");
    t_checkl(e.fk, P_DR, "the focus stays where it was");
    ctrl_key(KEY_DOWN);
    ctrl_key(KEY_DOWN);
    t_check(e.p.octave == 3 && strcmp(e.msg, "Octave 3") == 0, "Ctrl+Down lowers it");
    editor_undo(&e);
    t_checkl(e.p.octave, 4, "each press is an undo step");
    editor_undo(&e);
    t_checkl(e.p.octave, 5, "two presses, two steps");
    for (i = 0; i < 10; i++) ctrl_key(KEY_UP);
    t_checkl(e.p.octave, 7, "it stops at 7");
    for (i = 0; i < 10; i++) ctrl_key(KEY_DOWN);
    t_check(e.p.octave == 0 && strcmp(e.msg, "Octave 0") == 0, "and at 0");

    t_case("Ctrl+R does nothing: no action, no change to the patch, the message or the sound");
    fresh_chip(3);
    open_base(3, 0);
    e.fk = P_AR;
    editor_change(&e, 1, 0);
    {
        Patch before = e.p;
        char msg[sizeof e.msg];

        memcpy(msg, e.msg, sizeof msg);
        keyons = 0;
        t_checkl(ctrl_key(0x13), EA_NONE, "Ctrl+R asks nothing of the main loop");
        t_check(memcmp(&e.p, &before, sizeof before) == 0 && e.dirty == 1, "the patch is as it was, still unsaved");
        t_check(memcmp(msg, e.msg, sizeof msg) == 0 && keyons == 0 && e.nheld == 0, "no message, and R does not sound");
    }

    t_case("a held Ctrl+Up is one undo step, and the prompt guards leaving");
    open_base(3, 0);
    editor_event(&e, SC_CTRL);
    editor_event(&e, KEY_UP);
    editor_event(&e, KEY_UP);
    editor_event(&e, KEY_UP);
    editor_event(&e, KEY_UP | KBD_BREAK);
    editor_event(&e, SC_CTRL | KBD_BREAK);
    t_checkl(e.p.octave, 7, "three makes of the key: octave 7");
    editor_undo(&e);
    t_checkl(e.p.octave, 4, "one undo returns the whole run");
    editor_redo(&e);
    t_checkl(editor_leave(&e, &lib, EL_NEXT, err, sizeof err), 0, "an octave change is unsaved: leaving asks");
    t_checkl(e.prompt, 1, "the prompt is open");

    t_case("the piano always plays from KB_LOW, the patch's octave shifts the voice");
    fresh_chip(3);
    open_base(3, 0);
    editor_key_down(&e, 12);
    t_check(e.nheld == 1 && e.held[0] == 12, "key 12 is held");
    editor_release(&e);
    ctrl_key(KEY_UP);
    editor_key_down(&e, 12);
    t_check(e.nheld == 1 && e.held[0] == 12, "and still key 12 at another octave");
    editor_release(&e);

    t_case("no chip: the editor edits, the piano says it cannot play");
    open_base(0, 0);
    e.fk = P_AR;
    editor_change(&e, 1, 0);
    t_checkl(e.dirty, 1, "still edits");
    editor_key_down(&e, 2);
    t_check(strstr(e.msg, "cannot play") != NULL, "the message area says it cannot play");
    fresh_chip(3);

    t_case("the keys through the key table");
    open_base(3, 0);
    e.mods = 0;
    editor_event(&e, 0x2C);
    editor_event(&e, 0x2C);
    t_checkl(e.nheld, 1, "Z down, then its typematic repeat: one key");
    editor_event(&e, 0x2C | KBD_BREAK);
    t_checkl(e.nheld, 0, "Z up releases it");
    editor_event(&e, 0x1D);
    editor_event(&e, 0x48 | KBD_EXT);
    t_checkl(e.p.octave, 5, "Ctrl+Up raises the patch's octave");
    editor_event(&e, 0x2C);
    t_checkl(e.nheld, 0, "a piano letter with Ctrl held plays nothing");
    editor_event(&e, 0x1D | KBD_BREAK);
    t_checkl(editor_event(&e, 0x49 | KBD_EXT), EA_PREV, "PgUp asks for the previous patch");
    t_checkl(editor_event(&e, 0x01), EA_LIST, "Esc asks for the list");
    editor_event(&e, 0x50 | KBD_EXT);
    t_checkl(e.fk, P_DR, "Down moves the focus");
    editor_event(&e, 0x4D | KBD_EXT);
    editor_event(&e, 0x4D | KBD_EXT);
    editor_event(&e, 0x4D | KBD_EXT | KBD_BREAK);
    editor_event(&e, 0x1D);
    editor_event(&e, 0x2C);
    t_check(strcmp(e.msg, "Undo") == 0, "Ctrl+Z undoes");
    editor_event(&e, 0x1D | KBD_BREAK);
    editor_event(&e, 0x2C | KBD_BREAK);

    t_case("a click on a bar sets the value from the position");
    open_base(3, 0);
    synth_hit(&e, 24, 6, &hit);
    t_check(hit.kind == SH_CELL && hit.k == 0 && hit.key == P_AR, "the value text of operator 1's Attack Rate");
    synth_hit(&e, 30, 7, &hit);
    t_check(hit.kind == SH_BAR && hit.k == 0 && hit.key == P_DR && hit.bw > 0, "a bar");
    editor_press(&e, &hit, hit.bx + hit.bw - 1);
    t_checkl(e.p.v2.op[0].v[P_DR], 15, "the last cell is the maximum");
    editor_press(&e, &hit, hit.bx);
    t_checkl(e.p.v2.op[0].v[P_DR], 0, "the first cell is 0");
    editor_press(&e, &hit, hit.bx + hit.bw / 2);
    for (i = 0; i < hit.bw; i++) editor_bar(&e, 0, P_DR, hit.bx, hit.bw, hit.bx + i, 1);
    t_checkl(e.p.v2.op[0].v[P_DR], 15, "the drag ends at the maximum");
    editor_undo(&e);
    t_checkl(e.p.v2.op[0].v[P_DR], 0, "a click and the drag after it are one step");
    synth_hit(&e, 66, 3, &hit);
    t_checkl(hit.kind, SH_BAR, "the Feedback bar");
    e.cur = 1;
    editor_press(&e, &hit, hit.bx + hit.bw - 1);
    t_check(e.p.v2.fb == 7 && e.cur == 1, "a click on it sets Feedback and keeps the selected operator");
    for (x = 0; x < 79; x++) {
        synth_hit(&e, x, 0, &hit);
        if (hit.kind == SH_OCTAVE) break;
    }
    t_checkl(hit.kind, SH_OCTAVE, "the Octave control");
    e.p.octave = 6;
    editor_press(&e, &hit, x);
    t_check(e.fk == F_OCTAVE && e.p.octave == 6, "a first click only focuses Octave");
    editor_press(&e, &hit, x);
    t_checkl(e.p.octave, 7, "a second click steps it");
    editor_press(&e, &hit, x);
    t_checkl(e.p.octave, 0, "and wraps from 7 to 0");
    synth_hit(&e, 24, 13, &hit);
    t_check(hit.kind == SH_CELL && hit.key == P_WAVE, "operator 1's Waveform cell");
    e.p.v2.op[0].v[P_WAVE] = 6;
    editor_press(&e, &hit, 24);
    t_check(e.fk == P_WAVE && e.p.v2.op[0].v[P_WAVE] == 6, "a first click only focuses Waveform");
    editor_press(&e, &hit, 24);
    t_checkl(e.p.v2.op[0].v[P_WAVE], 7, "a second click steps it on an OPL3");
    editor_press(&e, &hit, 24);
    t_checkl(e.p.v2.op[0].v[P_WAVE], 0, "and wraps from 7 to 0");
    fresh_chip(2);
    open_base(2, 0);
    e.p.v2.op[0].v[P_WAVE] = 3;
    editor_press(&e, &hit, 24);
    editor_press(&e, &hit, 24);
    t_checkl(e.p.v2.op[0].v[P_WAVE], 0, "on an OPL2 it wraps from 3 to 0");
    e.p.v2.op[0].v[P_WAVE] = 5;
    editor_press(&e, &hit, 24);
    t_checkl(e.p.v2.op[0].v[P_WAVE], 0, "a value above the limit goes down, never up");
    fresh_chip(3);
    open_base(3, 0);
    synth_hit(&e, 3 + 12, 24, &hit);
    t_check(hit.kind == SH_PIANO && hit.key == 12, "a piano key");
    synth_hit(&e, 74, 24, &hit);
    t_checkl(hit.kind, SH_HELP, "F1 Help");

    t_case("PgUp and PgDn walk the list order across banks and wrap");
    put_patch("EDTREE\\PROG\\FACTORY\\PATCHES\\AAA.RBP", 0);
    put_patch("EDTREE\\PROG\\FACTORY\\PATCHES\\BBB.RBP", 1);
    put_patch("EDTREE\\PROG\\PATCHES\\USER\\CCC.RBP", 0);
    put_patch("EDTREE\\PROG\\PATCHES\\BANK\\DDD.RBP", 1);
    put_patch("EDTREE\\PROG\\PATCHES\\BANK\\EEE.RBP", 0);
    put_patch("EDTREE\\PROG\\PATCHES\\ZETA\\FFF.RBP", 1);
    log_open("EDTREE.LOG");
    memset(&lib, 0, sizeof lib);
    t_checkl(lib_open(&lib, PROG, NULL), 0, "open");
    t_checkl(lib_load(&lib, NULL, NULL), 0, "load");
    t_checkl(editor_load(&e, &lib, 0, err, sizeof err), 0, "load the first patch");
    t_check(strcmp(e.p.name, "AAA") == 0 && e.pos == 1 && e.total == 6, "AAA is 1 of 6");
    t_check(strcmp(e.folder, "FACTORY") == 0 && e.bpos == 1 && e.btotal == 2, "and 1 of 2 in FACTORY");
    editor_key_down(&e, 5);
    e.fk = P_AR;
    editor_change(&e, -1, 0);
    editor_change(&e, 1, 0);
    keyoffs = 0;
    t_checkl(editor_leave(&e, &lib, EL_NEXT, err, sizeof err), 0, "PgDn on a dirty patch asks first");
    t_check(e.prompt == 1 && strcmp(e.p.name, "AAA") == 0, "the prompt is open over AAA");
    t_checkl(editor_act(&e, &lib, EA_PICK + 1, err, sizeof err), 0, "Discard goes on to the next patch");
    t_check(strcmp(e.p.name, "BBB") == 0 && e.pos == 2, "FACTORY\\BBB");
    t_check(e.nheld == 0 && keyoffs >= 1, "the held note was released");
    t_checkl(e.dirty, 0, "the new patch is clean");
    editor_undo(&e);
    t_check(strcmp(e.msg, "Nothing to undo") == 0, "switching patch cleared undo");
    editor_leave(&e, &lib, EL_NEXT, err, sizeof err);
    t_check(strcmp(e.p.name, "CCC") == 0 && strcmp(e.folder, "USER") == 0, "PgDn at a bank's end goes on into USER");
    t_check(e.bpos == 1 && e.btotal == 1, "1 of 1 in USER");
    editor_leave(&e, &lib, EL_NEXT, err, sizeof err);
    t_check(strcmp(e.p.name, "DDD") == 0 && strcmp(e.folder, "BANK") == 0 && e.bpos == 1 && e.btotal == 2, "then BANK");
    editor_leave(&e, &lib, EL_NEXT, err, sizeof err);
    t_check(strcmp(e.p.name, "EEE") == 0 && e.bpos == 2 && e.btotal == 2, "2 of 2 in BANK");
    editor_leave(&e, &lib, EL_NEXT, err, sizeof err);
    editor_leave(&e, &lib, EL_NEXT, err, sizeof err);
    t_check(strcmp(e.p.name, "AAA") == 0 && e.pos == 1, "PgDn from the last wraps to the first");
    editor_leave(&e, &lib, EL_PREV, err, sizeof err);
    t_check(strcmp(e.p.name, "FFF") == 0 && e.pos == 6, "PgUp from the first wraps to the last");

    t_case("Ctrl+PgUp and Ctrl+PgDn go to the first patch of the previous or next bank, wrapping");
    editor_load(&e, &lib, 1, err, sizeof err);
    t_checkl(ctrl_key(KEY_PGDN), EA_BNEXT, "Ctrl+PgDn asks for the next bank");
    t_checkl(ctrl_key(KEY_PGUP), EA_BPREV, "Ctrl+PgUp asks for the previous bank");
    t_checkl(key_lookup(K_SYNTH, KEY_PGDN, 0), KID_PGDN, "PgDn alone is still the next patch");
    editor_act(&e, &lib, EA_BNEXT, err, sizeof err);
    t_check(strcmp(e.p.name, "CCC") == 0, "from BBB, the first patch of USER");
    editor_act(&e, &lib, EA_BNEXT, err, sizeof err);
    t_check(strcmp(e.p.name, "DDD") == 0 && e.bpos == 1, "then of BANK");
    editor_load(&e, &lib, 4, err, sizeof err);
    editor_act(&e, &lib, EA_BNEXT, err, sizeof err);
    t_check(strcmp(e.p.name, "FFF") == 0, "from the last patch of BANK, the first of ZETA");
    editor_act(&e, &lib, EA_BNEXT, err, sizeof err);
    t_check(strcmp(e.p.name, "AAA") == 0 && e.pos == 1, "from the last bank, wrapping to the first of FACTORY");
    editor_act(&e, &lib, EA_BPREV, err, sizeof err);
    t_check(strcmp(e.p.name, "FFF") == 0, "Ctrl+PgUp from the first bank wraps to the last");
    editor_act(&e, &lib, EA_BPREV, err, sizeof err);
    t_check(strcmp(e.p.name, "DDD") == 0, "and goes to the first patch of BANK, not its last");
    editor_load(&e, &lib, 1, err, sizeof err);
    editor_act(&e, &lib, EA_BPREV, err, sizeof err);
    t_check(strcmp(e.p.name, "FFF") == 0, "from the second patch of FACTORY, the previous bank is the last one");
    editor_load(&e, &lib, 2, err, sizeof err);
    editor_act(&e, &lib, EA_BPREV, err, sizeof err);
    t_check(strcmp(e.p.name, "AAA") == 0, "and from USER, the first patch of FACTORY");

    t_case("the top row's four arrows, and a dirty patch asks first");
    editor_load(&e, &lib, 0, err, sizeof err);
    synth_hit(&e, 6, 0, &hit);
    t_checkl(editor_press(&e, &hit, 6), EA_BPREV, "the Bank arrow on the left");
    synth_hit(&e, 17, 0, &hit);
    t_checkl(editor_press(&e, &hit, 17), EA_BNEXT, "the Bank arrow on the right");
    synth_hit(&e, 27, 0, &hit);
    t_checkl(editor_press(&e, &hit, 27), EA_PREV, "the Patch arrow on the left");
    synth_hit(&e, 38, 0, &hit);
    t_checkl(editor_press(&e, &hit, 38), EA_NEXT, "the Patch arrow on the right");
    synth_hit(&e, 10, 0, &hit);
    t_checkl(hit.kind, SH_NONE, "the bank's name is not a control");
    synth_hit(&e, 32, 0, &hit);
    t_checkl(hit.kind, SH_NONE, "nor is the patch's");
    e.fk = P_AR;
    editor_change(&e, -1, 0);
    t_checkl(editor_act(&e, &lib, EA_BNEXT, err, sizeof err), 0, "Ctrl+PgDn on a dirty patch asks first");
    t_check(e.prompt == 1 && e.pend == EL_BNEXT + 1 && strcmp(e.p.name, "AAA") == 0, "the prompt guards the bank jump");
    editor_act(&e, &lib, EA_PICK + 1, err, sizeof err);
    t_check(strcmp(e.p.name, "CCC") == 0 && e.dirty == 0, "Discard goes on to the next bank");
    t_checkl(editor_leave(&e, &lib, EL_LIST, err, sizeof err), 1, "leaving for the list");

    t_case("a profile's sound opens in profile mode: the top row's fields and the baseline");
    fresh_chip(3);
    fresh_profile();
    t_checkl(editor_open_sound(&e, &pe, 1, 3), 0, "Squeal opens");
    t_check(e.prof == &pe && e.snd == 1 && strcmp(e.spec, "USER\\GPC2") == 0 && strcmp(e.sound_name, "Squeal") == 0,
            "the profile and the sound are on the top row's own fields");
    t_check(e.bpos == 2 && e.btotal == 3 && strcmp(e.folder, "USER") == 0 && strcmp(e.file, "SQUEAL") == 0, "2 of 3, in USER");
    t_check(e.dirty == 0 && e.n == 2 && e.chip == 3 && file_is(USER_GPC2 "\\SQUEAL.RBP", &e.p), "clean, the voice as the file holds it");
    t_checkl(pe.focus, PF_SOUNDS + 1, "the Profile screen's focus follows the sound");
    t_check(e.prompt == 0 && e.dialog == 0 && e.help == 0, "no prompt, dialog or help");
    t_checkl(editor_open_sound(&e, &pe, 3, 3), -1, "a sound the profile does not have");
    t_check(e.snd == 1, "leaves the editor as it was");
    t_checkl(profed_open(&pe, &plb, plib_find(&plb, "FACTORY", "GPC"), perr, sizeof perr), 0, "ReBeep's own GPC opens on the screen");
    t_checkl(editor_open_sound(&e, &pe, 0, 3), -1, "but never in the editor: its sounds are copied first");

    t_case("a sound that arrives changed opens dirty with its change in place, and undo goes back to the file");
    fresh_profile();
    memset(&taken, 0, sizeof taken);
    taken.octave = 4;
    taken.v2.op[0].v[P_AR] = 3;
    profed_take(&pe, 0, &taken);
    t_checkl(editor_open_sound(&e, &pe, 0, 3), 0, "Engine opens");
    t_check(e.dirty == 1 && patch_equal(&e.p, &taken), "dirty, the change in place");
    t_check(patch_read(USER_GPC2 "\\ENGINE.RBP", &disk, perr, sizeof perr) == 0 && disk.v2.op[0].v[P_AR] == 10, "the file is as it was");
    editor_undo(&e);
    t_check(e.dirty == 0 && e.p.v2.op[0].v[P_AR] == 10, "undo is the file's voice, clean");
    editor_redo(&e);
    t_check(e.dirty == 1 && e.p.v2.op[0].v[P_AR] == 3, "redo is the change again, dirty");
    tweak();
    editor_undo(&e);
    editor_undo(&e);
    t_check(e.dirty == 0 && e.p.v2.op[0].v[P_AR] == 10, "undo back to the baseline clears dirty");

    t_case("Ctrl+S writes the sound's own file in the profile's folder and nothing else");
    fresh_profile();
    editor_open_sound(&e, &pe, 1, 3);
    t_checkl(count_in(FACTORY_GPC "\\*.*"), 4, "ReBeep's GPC has its four files");
    na = dos_read_file(USER_GPC2 "\\GPC2.RBG", text_a, sizeof text_a);
    tweak();
    e.fk = P_AR;
    editor_change(&e, 1, 0);
    t_checkl(e.dirty, 1, "edited");
    t_check(file_is(USER_GPC2 "\\SQUEAL.RBP", &e.p) == 0, "the file is not written by an edit");
    t_checkl(press_key(1, SCAN_S), 0, "Ctrl+S goes on editing");
    t_check(e.dialog == 0 && e.prompt == 0, "with no dialog");
    t_check(e.dirty == 0 && strcmp(e.msg, "Saved Squeal") == 0 && e.msgRole == R_TEXT, "clean, and says what it saved");
    t_check(file_is(USER_GPC2 "\\SQUEAL.RBP", &e.p) && disk.v2.op[0].v[P_AR] == 12, "the sound's file holds it");
    t_check(held_is(1, &e.p) && pe.pr.sound[1].changed == 0 && pe.saved == 0 && profed_unsaved(&pe) == 0,
            "the profile's copy is the saved one, clean");
    t_check(patch_read(USER_GPC2 "\\ENGINE.RBP", &disk, perr, sizeof perr) == 0 && disk.v2.op[0].v[P_AR] == 10 &&
                patch_read(USER_GPC2 "\\SIREN.RBP", &disk, perr, sizeof perr) == 0 && disk.v2.op[0].v[P_AR] == 12,
            "the other sounds' files are as they were");
    nb = dos_read_file(USER_GPC2 "\\GPC2.RBG", text_b, sizeof text_b);
    t_check(na > 0 && na == nb && memcmp(text_a, text_b, (size_t)na) == 0, "so is the profile's own file, byte for byte");
    t_checkl(count_in(USER_GPC2 "\\*.*"), 4, "no file is left or added in the profile's folder");
    t_checkl(count_in(FACTORY_GPC "\\*.*"), 4, "nothing is added to FACTORY");
    t_check(patch_read(FACTORY_GPC "\\ENGINE.RBP", &disk, perr, sizeof perr) == 0 && disk.v2.op[0].v[P_AR] == 10, "and its sounds are as they were");
    tweak();
    t_checkl(e.dirty, 1, "a later edit is dirty again");
    editor_undo(&e);
    t_check(e.dirty == 0, "and undo to what was saved is clean");

    t_case("a failed write keeps the file, says why and stays unsaved");
    fresh_profile();
    editor_open_sound(&e, &pe, 0, 3);
    tweak();
    {
        FILE *f = fopen(USER_GPC2 "\\ENGINE.$$$", "wb");

        if (f != NULL) fclose(f);
        _dos_setfileattr(USER_GPC2 "\\ENGINE.$$$", _A_RDONLY);
    }
    press_key(1, SCAN_S);
    t_check(e.dirty == 1 && e.msgRole == R_WARNING && e.msg[0] != '\0', "dirty, with the reason in the warning colour");
    t_check(patch_read(USER_GPC2 "\\ENGINE.RBP", &disk, perr, sizeof perr) == 0 && disk.v2.op[0].v[P_AR] == 10, "the file is as it was");
    t_check(pe.pr.sound[0].changed == 0 && held_is(0, &e.p) == 0, "the profile has not been given the sound");
    _dos_setfileattr(USER_GPC2 "\\ENGINE.$$$", _A_NORMAL);
    remove(USER_GPC2 "\\ENGINE.$$$");

    t_case("PgUp and PgDn step through the profile's sounds, wrapping, and the top row follows");
    fresh_profile();
    editor_open_sound(&e, &pe, 0, 3);
    press_key(0, KEY_PGUP);
    t_check(e.snd == 2 && strcmp(e.sound_name, "Siren") == 0 && e.bpos == 3 && e.btotal == 3 && pe.focus == PF_SOUNDS + 2,
            "PgUp from the first wraps to the last");
    t_check(file_is(USER_GPC2 "\\SIREN.RBP", &e.p) && e.dirty == 0, "its file's voice, clean");
    press_key(0, KEY_PGDN);
    t_check(e.snd == 0 && strcmp(e.sound_name, "Engine") == 0 && e.bpos == 1, "PgDn from the last wraps to the first");
    press_key(0, KEY_PGDN);
    t_check(e.snd == 1 && strcmp(e.sound_name, "Squeal") == 0 && e.bpos == 2 && strcmp(e.spec, "USER\\GPC2") == 0, "and on");
    t_check(e.prof == &pe, "still in profile mode");
    editor_key_down(&e, 5);
    keyoffs = 0;
    press_key(0, KEY_PGDN);
    t_check(e.nheld == 0 && keyoffs >= 1, "a held note is released on the move");

    t_case("PgDn on a dirty sound asks: Cancel stays, Discard goes on and reloads, Save writes and goes on");
    fresh_profile();
    editor_open_sound(&e, &pe, 0, 3);
    tweak();
    t_checkl(press_key(0, KEY_PGDN), 0, "PgDn asks first");
    t_check(e.prompt == 1 && e.pend == EL_NEXT + 1 && e.snd == 0, "the prompt guards the move");
    t_checkl(editor_act(&e, NULL, EA_PICK + 2, perr, sizeof perr), 0, "Cancel");
    t_check(e.prompt == 0 && e.pend == 0 && e.snd == 0 && e.dirty == 1, "stays, dirty");
    t_check(pe.pr.sound[0].changed == 0 && held_is(0, &e.p) == 0, "the profile has not been given the sound");
    press_key(0, KEY_PGDN);
    t_checkl(editor_act(&e, NULL, EA_PICK + 1, perr, sizeof perr), 0, "Discard goes on to the next sound");
    t_check(e.snd == 1 && e.dirty == 0 && e.prompt == 0, "Squeal, clean");
    t_check(patch_read(USER_GPC2 "\\ENGINE.RBP", &disk, perr, sizeof perr) == 0 && disk.v2.op[0].v[P_DR] == 0 && held_is(0, &disk) &&
                pe.pr.sound[0].changed == 0, "Engine's file is untouched and the profile's copy is the file's, clean");
    tweak();
    press_key(0, KEY_PGUP);
    t_checkl(editor_act(&e, NULL, EA_PICK + 0, perr, sizeof perr), 0, "Save goes on to the previous sound");
    t_check(e.snd == 0 && e.dirty == 0, "Engine");
    t_check(patch_read(USER_GPC2 "\\SQUEAL.RBP", &disk, perr, sizeof perr) == 0 && disk.v2.op[0].v[P_DR] == 1 && held_is(1, &disk) &&
                pe.pr.sound[1].changed == 0, "Squeal's file holds the edit and the profile's copy is it, clean");
    t_check(e.dialog == 0, "no Save dialog came up");
    tweak();
    press_key(0, KEY_PGDN);
    {
        FILE *f = fopen(USER_GPC2 "\\ENGINE.$$$", "wb");

        if (f != NULL) fclose(f);
        _dos_setfileattr(USER_GPC2 "\\ENGINE.$$$", _A_RDONLY);
    }
    t_checkl(editor_act(&e, NULL, EA_PICK + 0, perr, sizeof perr), 0, "Save that fails does not go on");
    t_check(e.snd == 0 && e.dirty == 1 && e.prompt == 0 && e.pend == 0 && e.msgRole == R_WARNING, "stays, dirty, with the reason");
    _dos_setfileattr(USER_GPC2 "\\ENGINE.$$$", _A_NORMAL);
    remove(USER_GPC2 "\\ENGINE.$$$");

    t_case("Esc goes back to the Profile screen with the sound selected, and the profile shows each sound as left");
    fresh_profile();
    editor_open_sound(&e, &pe, 0, 3);
    press_key(0, KEY_PGDN);
    press_key(0, KEY_PGDN);
    t_checkl(press_key(0, SCAN_ESC), 1, "Esc leaves");
    t_check(pe.focus == PF_SOUNDS + 2 && profed_unsaved(&pe) == 0, "Siren is selected, nothing is unsaved");
    editor_open_sound(&e, &pe, 1, 3);
    tweak();
    t_checkl(press_key(0, SCAN_ESC), 0, "Esc on a dirty sound asks");
    t_check(e.prompt == 1 && e.pend == EL_LIST + 1, "the prompt guards the way back");
    t_checkl(editor_act(&e, NULL, EA_PICK + 2, perr, sizeof perr), 0, "Cancel stays");
    press_key(0, SCAN_ESC);
    t_checkl(editor_act(&e, NULL, EA_PICK + 1, perr, sizeof perr), 1, "Discard leaves");
    t_check(pe.focus == PF_SOUNDS + 1 && pe.pr.sound[1].changed == 0 && e.p.v2.op[0].v[P_DR] == 0 &&
                file_is(USER_GPC2 "\\SQUEAL.RBP", &e.p) && held_is(1, &e.p), "the file's voice, clean");
    editor_open_sound(&e, &pe, 1, 3);
    tweak();
    press_key(0, SCAN_ESC);
    t_checkl(editor_act(&e, NULL, EA_PICK + 0, perr, sizeof perr), 1, "Save leaves");
    t_check(pe.focus == PF_SOUNDS + 1 && pe.pr.sound[1].changed == 0 && held_is(1, &e.p) && file_is(USER_GPC2 "\\SQUEAL.RBP", &e.p),
            "the edit is saved and the profile has it, clean");
    t_check(profed_unsaved(&pe) == 0 && pe.saved == 0, "the profile has nothing to save");
    taken = e.p;
    taken.v2.op[0].v[P_AR] = 2;
    profed_take(&pe, 1, &taken);
    editor_open_sound(&e, &pe, 1, 3);
    t_checkl(e.dirty, 1, "a sound changed on the Profile screen arrives dirty");
    press_key(0, SCAN_ESC);
    t_checkl(editor_act(&e, NULL, EA_PICK + 1, perr, sizeof perr), 1, "Discard leaves");
    t_check(pe.pr.sound[1].changed == 0 && e.p.v2.op[0].v[P_AR] == 11 && held_is(1, &e.p),
            "and its change is gone: the profile's copy is the file's");

    t_case("the bank keys and the bank arrows do nothing on a profile's sound");
    fresh_profile();
    editor_open_sound(&e, &pe, 1, 3);
    t_checkl(ctrl_key(KEY_PGDN), EA_NONE, "Ctrl+PgDn asks for nothing");
    t_checkl(ctrl_key(KEY_PGUP), EA_NONE, "nor does Ctrl+PgUp");
    tweak();
    t_checkl(editor_act(&e, NULL, EA_BNEXT, perr, sizeof perr), 0, "a bank step does nothing, even on a dirty sound");
    t_check(e.prompt == 0 && e.snd == 1 && e.dirty == 1, "no prompt, no move");
    synth_hit(&e, 6, 0, &hit);
    t_checkl(hit.kind, SH_NONE, "no bank arrow at the left of the row");
    synth_hit(&e, 17, 0, &hit);
    t_checkl(hit.kind, SH_NONE, "none at col 17");
    synth_hit(&e, 27, 0, &hit);
    t_checkl(hit.kind, SH_NONE, "the patch editor's patch arrow is gone");
    synth_hit(&e, 38, 0, &hit);
    t_checkl(hit.kind, SH_NONE, "and its other");
    synth_hit(&e, 26, 0, &hit);
    t_checkl(editor_press(&e, &hit, 26), EA_PREV, "the left arrow beside the sound's name steps back");
    synth_hit(&e, 43, 0, &hit);
    t_checkl(editor_press(&e, &hit, 43), EA_NEXT, "the right arrow steps on");
    hit.kind = SH_BPREV;
    t_checkl(editor_press(&e, &hit, 0), EA_NONE, "a bank click does nothing");
    hit.kind = SH_BNEXT;
    t_checkl(editor_press(&e, &hit, 0), EA_NONE, "either way");
    synth_hit(&e, 30, 0, &hit);
    t_checkl(hit.kind, SH_NONE, "the sound's name is not a control");
    synth_hit(&e, 58, 0, &hit);
    t_checkl(hit.kind, SH_VARIANT, "Variant is where it was");
    synth_hit(&e, 72, 0, &hit);
    t_checkl(hit.kind, SH_OCTAVE, "and Octave");

    t_case("the editor still works the usual way after a profile's sound");
    editor_load(&e, &lib, 0, err, sizeof err);
    t_check(e.prof == NULL && strcmp(e.p.name, "AAA") == 0 && e.bpos == 1 && e.btotal == 2, "a patch opens in the usual mode");
    t_checkl(ctrl_key(KEY_PGDN), EA_BNEXT, "Ctrl+PgDn is the next bank again");
    synth_hit(&e, 6, 0, &hit);
    t_checkl(hit.kind, SH_BPREV, "and the Bank arrow is back");

    lib_free(&lib);
    log_close();

    opl_sink = NULL;
    editor_done();
    return t_done();
}
