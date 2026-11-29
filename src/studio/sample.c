/* SPDX-License-Identifier: MIT */
#include <malloc.h>
#include <stdio.h>
#include <string.h>

#include "roles.h"
#include "screens.h"

#define SAMPLE_VERSION "0.1.0"
#define SPLASH_SAMPLE_PERCENT 45

/* The patch list sample's nine rows, 12 lines with the folder rules, as many as the list window shows: three folders,
   USER\BELL selected in the All view. */
static const struct {
    const char *folder;
    const char *name;
    unsigned char has4, octave;
} list_rows[] = {
    {"FACTORY", "BELL", 0, 4}, {"FACTORY", "BRASS", 0, 4}, {"FACTORY", "FLUTE", 0, 4},
    {"FACTORY", "ORGAN", 0, 4}, {"USER", "BELL", 1, 5}, {"USER", "MYLEAD", 1, 3},
    {"USER", "SLAPBASS", 0, 4}, {"HEXX", "ELEC_GTR", 0, 4}, {"HEXX", "ORGAN", 0, 4}
};
#define LIST_SAMPLE_ROWS ((int)(sizeof list_rows / sizeof list_rows[0]))

/* BRASS as the mockup's first sample patch: 4-OP then 2-OP operators in the P_* order. */
static const unsigned char brass4[4][P_COUNT] = {
    {10, 4, 11, 6, 38, 1, 1, 0, 0, 1, 1, 0}, {11, 3, 13, 7, 60, 0, 1, 0, 0, 1, 1, 0},
    {9, 5, 10, 7, 30, 2, 2, 2, 0, 1, 1, 1}, {12, 2, 14, 7, 56, 1, 1, 0, 0, 1, 1, 0}
};
static const unsigned char brass2[2][P_COUNT] = {
    {10, 4, 11, 6, 40, 1, 1, 1, 0, 1, 1, 0}, {12, 3, 13, 7, 61, 0, 1, 0, 0, 1, 1, 0}
};

const char *sample_version(void)
{
    return SAMPLE_VERSION;
}

void sample_detect(Detect *d)
{
    memset(d, 0, sizeof *d);
    d->chip = 3;
    strcpy(d->card, "Sound Blaster 16");
    d->mouse = 1;
    strcpy(d->folder, "C:\\REBEEP");
    d->cfg_state = 0;
    d->factory = 4;
    d->user = 3;
    d->banks = 1;
    d->patches_ok = 1;
    d->log_ok = 1;
    strcpy(d->log_path, "C:\\REBEEP\\RBSTUDIO.LOG");
}

/* FACTORY\BRASS, 2 of 4 in its bank and 2 of 9 in the list, with operator 2's Attack Rate edited (so the * shows),
   operator 2's Attack Rate in focus, an OPL3, C4 and G4 held, no message. */
void sample_editor(Editor *e, int variant)
{
    int k;

    memset(e, 0, sizeof *e);
    strcpy(e->p.name, "BRASS");
    e->p.octave = 4;
    e->p.has4 = 1;
    e->p.v4.conn = 2;
    e->p.v4.fb = 5;
    e->p.v2.conn = 0;
    e->p.v2.fb = 5;
    for (k = 0; k < 4; k++) memcpy(e->p.v4.op[k].v, brass4[k], P_COUNT);
    for (k = 0; k < 2; k++) memcpy(e->p.v2.op[k].v, brass2[k], P_COUNT);
    e->p.v4.op[1].v[P_AR] = 12;
    e->n = variant;
    e->chip = 3;
    e->fk = P_AR;
    e->cur = 1;
    e->lastP = P_AR;
    e->dirty = 1;
    strcpy(e->folder, "FACTORY");
    strcpy(e->file, "BRASS");
    e->pos = 2;
    e->total = LIST_SAMPLE_ROWS;
    e->bpos = 2;
    e->btotal = 4;
    e->held[0] = 12;
    e->held[1] = 19;
    e->nheld = 2;
    e->msgRole = R_TEXT;
}

#define LAB_COUNT 6
#define KQ4_COUNT 45
#define SQ1_COUNT 96
#define LIST_SAMPLE_TOTAL (LIST_SAMPLE_ROWS + KQ4_COUNT + LAB_COUNT + SQ1_COUNT)

static const char *const lab_names[LAB_COUNT] = {"BELL", "BELL-2", "DRUMS-1", "JAZZELEC", "POKEMON", "SUBBASS"};

static void put_entry(Entry __far *out, const char *folder, const char *name, int has4, int octave)
{
    Entry en;

    memset(&en, 0, sizeof en);
    strcpy(en.folder, folder);
    strcpy(en.name, name);
    en.has4 = (unsigned char)has4;
    en.octave = (unsigned char)octave;
    *out = en;
}

/* The sample library, built into a far block, its size in count. Without bank: the rows above alone. With
   it: those rows, then the banks KQ4, LAB and SQ1 (the lab set's files: TKQ4-000, TKQ4-002,
   TKQ4-005 to 047; six named patches; TSQ1-000 to 095), 2-op at octave 4, 156 patches. Returns NULL when memory runs
   out. */
static Entry __far *sample_entries(int bank, int *count)
{
    Entry __far *rows = (Entry __far *)_fmalloc(sizeof(Entry) * LIST_SAMPLE_TOTAL);
    char name[9];
    int at = 0;
    int i;

    if (rows == NULL) return NULL;
    for (i = 0; i < LIST_SAMPLE_ROWS; i++) {
        put_entry(&rows[at++], list_rows[i].folder, list_rows[i].name, list_rows[i].has4, list_rows[i].octave);
    }
    if (!bank) {
        *count = at;
        return rows;
    }
    for (i = 0; i < KQ4_COUNT; i++, at++) {
        sprintf(name, "TKQ4-%03d", i < 2 ? i * 2 : i + 3);
        put_entry(&rows[at], "KQ4", name, 0, 4);
    }
    for (i = 0; i < LAB_COUNT; i++, at++) put_entry(&rows[at], "LAB", lab_names[i], 0, 4);
    for (i = 0; i < SQ1_COUNT; i++, at++) {
        sprintf(name, "TSQ1-%03d", i);
        put_entry(&rows[at], "SQ1", name, 0, 4);
    }
    *count = at;
    return rows;
}

/* The patch list: the All view with USER\BELL selected, or (`bank`) the bank view of KQ4 with its first patch. */
static void sample_list(int bank)
{
    Library lib;
    int sel;
    int view = 0;

    memset(&lib, 0, sizeof lib);
    lib.entries = sample_entries(bank, &lib.count);
    if (lib.entries == NULL) return;
    lib.cap = lib.count;
    sel = lib_find(&lib, bank ? "KQ4\\TKQ4-000" : "USER\\BELL");
    if (bank) view = list_view_back(&lib, 1, sel);
    list_draw(&lib, view, sel, list_scroll(&lib, view, sel, 0), NULL, NULL);
    lib_free(&lib);
}

/* The Profile screen's six sounds, the same in every state: the patch each plays, its name and what it plays during. */
static const struct {
    const char *patch;
    const char *name;
    const char *desc;
} sound_rows[] = {
    {"INTRO", "Intro music", "The intro and the trophy screen"}, {"MENU", "Menu music", "The menus"},
    {"ENGINE", "Engine", "The whole race"}, {"LIGHTS", "Start lights", "The red, yellow and green lights"},
    {"SQUEAL", "Squeal", "Tire squeals and gear changes"}, {"FALLBK", "Other sounds", "Anything the profile doesn't recognize"}
};
#define SOUND_SAMPLE_ROWS ((int)(sizeof sound_rows / sizeof sound_rows[0]))

/* The patch list a sound's patch is chosen from, under the path and heading of USER\GPC2's Engine: the patch list sample's
   nine patches with FACTORY\BRASS selected, and GPC (FACTORY), the profile USER\GPC2 came from, first: its six sounds,
   each a 2-op patch at the game's pitch. */
static void sample_choose(void)
{
    static const ListLook look = {"ReBeep  " "\xAF" "  Game Profiles  " "\xAF" "  USER\\GPC2  " "\xAF" "  Engine",
                                  "Choose the patch for Engine", 1};
    static OriginRow origin[SOUND_SAMPLE_ROWS];
    Library lib;
    int sel;
    int i;

    memset(&lib, 0, sizeof lib);
    lib.entries = sample_entries(0, &lib.count);
    if (lib.entries == NULL) return;
    lib.cap = LIST_SAMPLE_TOTAL;
    for (i = 0; i < SOUND_SAMPLE_ROWS; i++) {
        strcpy(origin[i].patch, sound_rows[i].patch);
        strcpy(origin[i].name, sound_rows[i].name);
        origin[i].octave = 4;
    }
    lib_origin_add(&lib, "FACTORY\\PROFILES\\GPC", "GPC (FACTORY)", origin, SOUND_SAMPLE_ROWS);
    sel = lib_find(&lib, "FACTORY\\BRASS");
    list_draw(&lib, 0, sel, list_scroll(&lib, 0, sel, 0), NULL, &look);
    lib_free(&lib);
}

/* The Profiles list sample: four profiles in three folders, FACTORY\GPC selected in the All view, built with no disk. */
static const struct {
    const char *folder;
    const char *name;
    const char *title;
} profile_rows[] = {
    {"FACTORY", "GPC", "Grand Prix Circuit"}, {"USER", "GPC2", "Grand Prix, loud engine"},
    {"USER", "GPCSOFT", "Grand Prix, soft squeal"}, {"HEXX", "GPC", "Grand Prix, quiet race"}
};
#define PROFILE_SAMPLE_ROWS ((int)(sizeof profile_rows / sizeof profile_rows[0]))

/* The Profiles list, or (`help`) its help over it. */
static void sample_profiles(int help)
{
    ProfLib pl;
    Library lib;
    char detected[48];
    int i;

    memset(&pl, 0, sizeof pl);
    memset(&lib, 0, sizeof lib);
    pl.entries = (ProfEntry __far *)_fmalloc(sizeof(ProfEntry) * PROFILE_SAMPLE_ROWS);
    if (pl.entries == NULL) return;
    for (i = 0; i < PROFILE_SAMPLE_ROWS; i++) {
        ProfEntry pe;

        memset(&pe, 0, sizeof pe);
        strcpy(pe.folder, profile_rows[i].folder);
        strcpy(pe.name, profile_rows[i].name);
        strcpy(pe.title, profile_rows[i].title);
        pl.entries[i] = pe;
    }
    pl.count = pl.cap = PROFILE_SAMPLE_ROWS;
    if (plib_mirror(&pl, &lib) == 0) {
        plist_draw(&pl, &lib, 0, 0, list_scroll(&lib, 0, 0, 0), NULL);
        if (help) {
            help_detected(detected, sizeof detected, 3, "Sound Blaster 16 at 220h");
            plist_help(detected, "C:\\REBEEP\\RBSTUDIO.LOG");
        }
    }
    lib_free(&lib);
    plib_free(&pl);
}

#define SOUND_ENGINE 2
#define SOUND_SQUEAL 4

static ProfEd sample_ed;

static void say_line(ProfEd *pe, int bang, const char *label, const char *value)
{
    SayLine *l = &pe->say[pe->nsay++];

    l->mark = bang ? '!' : ' ';
    strcpy(l->label, label);
    strcpy(l->value, value);
}

/* The Profile screen's states, built in a static ProfEd with no disk: ReBeep's own GPC ("profile", and "profile-firstcopy"
   over it); with Folder moved to USER and Engine changed ("profile-changed", and "profile-replace" over it); the player's
   USER\GPC2 with Engine changed ("profile-own", "profile-leave", "profile-firstsave" and "help-profile" over it); and GPC2
   with its Name typed to LOUDENG ("profile-copymove"). The prompts carry the lines profed works out for them. Draws nothing
   when memory runs out. */
static void sample_profile(const char *screen)
{
    ProfEd *pe = &sample_ed;
    int own = stricmp(screen, "profile") != 0 && stricmp(screen, "profile-changed") != 0 &&
              stricmp(screen, "profile-replace") != 0 && stricmp(screen, "profile-firstcopy") != 0;
    int copymove = stricmp(screen, "profile-copymove") == 0;
    int i;

    memset(pe, 0, sizeof *pe);
    if (prof_init(&pe->pr) < 0) return;
    pe->pr.nsounds = SOUND_SAMPLE_ROWS;
    for (i = 0; i < SOUND_SAMPLE_ROWS; i++) {
        _fstrcpy(pe->pr.sound[i].name, sound_rows[i].name);
        _fstrcpy(pe->pr.sound[i].desc, sound_rows[i].desc);
        pe->pr.sound[i].changed = 0;
    }
    pe->msgRole = R_TEXT;
    if (own) {
        strcpy(pe->from_folder, "USER");
        strcpy(pe->from_name, "GPC2");
        strcpy(pe->from_title, "Grand Prix, loud engine");
        strcpy(pe->pr.folder, "USER");
        strcpy(pe->pr.name, copymove ? "LOUDENG" : "GPC2");
        strcpy(pe->pr.title, pe->from_title);
        pe->focus = copymove ? PF_NAME : PF_SOUNDS + SOUND_SQUEAL;
        pe->changed = copymove ? PFC_NAME : 0;
        pe->pr.sound[SOUND_ENGINE].changed = (unsigned char)!copymove;
    } else {
        int moved = stricmp(screen, "profile") != 0 && stricmp(screen, "profile-firstcopy") != 0;

        strcpy(pe->from_folder, "FACTORY");
        strcpy(pe->from_name, "GPC");
        strcpy(pe->from_title, "Grand Prix Circuit");
        strcpy(pe->pr.folder, moved ? "USER" : "FACTORY");
        strcpy(pe->pr.name, "GPC");
        strcpy(pe->pr.title, pe->from_title);
        pe->factory = 1;
        pe->focus = PF_SOUNDS + SOUND_ENGINE;
        pe->changed = moved ? PFC_FOLDER : 0;
        pe->pr.sound[SOUND_ENGINE].changed = (unsigned char)moved;
    }
    if (copymove) {
        pe->prompt = PP_COPYMOVE;
        say_line(pe, 0, "Copy:", "USER\\LOUDENG, and keep USER\\GPC2");
        say_line(pe, 0, "Move:", "USER\\GPC2 becomes USER\\LOUDENG");
        say_line(pe, 0, "To load:", "REBEEP /G:USER\\LOUDENG");
    } else if (stricmp(screen, "profile-replace") == 0) {
        pe->prompt = PP_REPLACE;
        say_line(pe, 0, "Copies:", "GPC to USER\\GPC");
        say_line(pe, 1, "Replaces:", "USER\\GPC, your earlier copy");
        say_line(pe, 0, "To load:", "REBEEP /G:USER\\GPC");
    } else if (stricmp(screen, "profile-leave") == 0) {
        pe->prompt = PP_LEAVE;
        say_line(pe, 0, "", "\"GPC2\" is not saved.");
    } else if (stricmp(screen, "profile-firstcopy") == 0) {
        pe->prompt = PP_FIRSTCOPY;
        say_line(pe, 0, "", "The patch editor changes only your own profiles.");
        say_line(pe, 0, "", "Save your copy, USER\\GPC, first?");
    } else if (stricmp(screen, "profile-firstsave") == 0) {
        pe->prompt = PP_FIRSTSAVE;
        say_line(pe, 0, "", "\"Engine\" is not saved.");
        say_line(pe, 0, "", "Save GPC2 first, then edit Squeal?");
    }
    pe->help = stricmp(screen, "help-profile") == 0;
    profile_draw(pe);
    if (pe->help) {
        char detected[48];

        help_detected(detected, sizeof detected, 3, "Sound Blaster 16 at 220h");
        profile_help(detected, "C:\\REBEEP\\RBSTUDIO.LOG");
    }
    prof_free(&pe->pr);
}

static const char *const SAMPLE_SCREENS[] = {
    "detectlog", "splash", "splash-load", "menu", "patchlist", "patchlist-bank", "synth-4op", "synth-2op", "help1-4op", "help2-4op", "help1-2op",
    "help2-2op", "save-4op", "save-2op", "savedlg-4op", "profiles", "help-profiles", "profile", "profile-changed",
    "profile-own", "profile-replace", "profile-copymove", "profile-leave", "help-profile",
    "profile-choose", "profile-firstcopy", "profile-firstsave", "synth-profile", "help1-profile"
};

int sample_known(const char *screen)
{
    int i;

    for (i = 0; i < (int)(sizeof SAMPLE_SCREENS / sizeof SAMPLE_SCREENS[0]); i++) {
        if (stricmp(screen, SAMPLE_SCREENS[i]) == 0) return 1;
    }
    return 0;
}

/* The Save dialog's first state for FACTORY\BRASS: the name, the bank USER, and the two lines it works out. */
static void sample_dialog(Editor *e)
{
    SaveDlg *d = &e->dlg;

    e->dialog = 1;
    strcpy(d->name, "BRASS");
    strcpy(d->folder, "USER");
    d->banks = 1;
    d->nsay = 2;
    d->ok = 1;
    d->say[0].mark = ' ';
    strcpy(d->say[0].label, "New patch:");
    strcpy(d->say[0].value, "USER\\BRASS.RBP");
    d->say[1].mark = ' ';
    strcpy(d->say[1].label, "To load:");
    strcpy(d->say[1].value, "REBEEP /P:USER\\BRASS");
}

/* The editor on a profile's sound, USER\GPC2's Engine (3 of 6) with the sample's values and unsaved edits, as "synth-profile"
   draws it, or (`help`) with page 1 of the help over it as "help1-profile". */
static Editor sound_ed;

static void sample_sound(int help)
{
    char detected[48];

    sample_editor(&sound_ed, 4);
    sound_ed.prof = &sample_ed;
    sound_ed.snd = SOUND_ENGINE;
    strcpy(sound_ed.spec, "USER\\GPC2");
    strcpy(sound_ed.sound_name, "Engine");
    strcpy(sound_ed.folder, "USER");
    strcpy(sound_ed.file, "ENGINE");
    sound_ed.pos = sound_ed.bpos = SOUND_ENGINE + 1;
    sound_ed.total = sound_ed.btotal = SOUND_SAMPLE_ROWS;
    synth_draw(&sound_ed);
    if (help) {
        help_detected(detected, sizeof detected, 3, "Sound Blaster 16 at 220h");
        help_draw(1, 1, detected, "C:\\REBEEP\\RBSTUDIO.LOG");
    }
}

/* A help, save or Save dialog screen name is "<what>[page]-<variant>": the page digit and the variant's operator count. */
static void sample_overlay(const char *screen)
{
    Editor e;
    char detected[48];
    int variant = screen[strlen(screen) - 3] == '4' ? 4 : 2;

    sample_editor(&e, variant);
    synth_draw(&e);
    if (strnicmp(screen, "savedlg", 7) == 0) {
        sample_dialog(&e);
        dialog_draw(&e);
    } else if (strnicmp(screen, "save", 4) == 0) {
        e.prompt = 1;
        e.pend = EL_NEXT + 1;
        save_draw(&e);
    } else {
        help_detected(detected, sizeof detected, 3, "Sound Blaster 16 at 220h");
        help_draw(screen[4] - '0', 0, detected, "C:\\REBEEP\\RBSTUDIO.LOG");
    }
}

void sample_draw(const char *screen)
{
    if (stricmp(screen, "detectlog") == 0) {
        Detect d;
        int i;

        sample_detect(&d);
        detlog_begin(SAMPLE_VERSION);
        for (i = 0; i < DETLOG_LINES; i++) detlog_line(&d, i);
    } else if (stricmp(screen, "splash") == 0) {
        splash_draw(SAMPLE_VERSION);
    } else if (stricmp(screen, "splash-load") == 0) {
        splash_draw(SAMPLE_VERSION);
        splash_loading(SPLASH_SAMPLE_PERCENT);
    } else if (stricmp(screen, "menu") == 0) {
        menu_draw(MENU_PROFILES);
    } else if (stricmp(screen, "patchlist") == 0 || stricmp(screen, "patchlist-bank") == 0) {
        sample_list(stricmp(screen, "patchlist-bank") == 0);
    } else if (stricmp(screen, "profile-choose") == 0) {
        sample_choose();
    } else if (stricmp(screen, "profiles") == 0 || stricmp(screen, "help-profiles") == 0) {
        sample_profiles(stricmp(screen, "help-profiles") == 0);
    } else if (strnicmp(screen, "profile", 7) == 0 || stricmp(screen, "help-profile") == 0) {
        sample_profile(screen);
    } else if (stricmp(screen, "synth-profile") == 0 || stricmp(screen, "help1-profile") == 0) {
        sample_sound(stricmp(screen, "help1-profile") == 0);
    } else if (stricmp(screen, "synth-4op") == 0 || stricmp(screen, "synth-2op") == 0) {
        Editor e;

        sample_editor(&e, stricmp(screen, "synth-4op") == 0 ? 4 : 2);
        synth_draw(&e);
    } else {
        sample_overlay(screen);
    }
}
