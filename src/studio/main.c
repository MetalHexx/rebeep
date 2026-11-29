/* ReBeep Studio. SPDX-License-Identifier: MIT */
#include <dos.h>
#include <i86.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "version.h"
#include "dice.h"
#include "dos.h"
#include "editor.h"
#include "jingle.h"
#include "kbd.h"
#include "keys.h"
#include "library.h"
#include "log.h"
#include "mouse.h"
#include "opl.h"
#include "origin.h"
#include "preview.h"
#include "profed.h"
#include "rebeep.h"
#include "roles.h"
#include "screens.h"
#include "settings.h"
#include "video.h"

#define BENCH_FILE "BENCH.TXT"
#define BENCH_TICKS 92UL          /* each figure runs at least this many BIOS ticks: just over 5 s */
#define BENCH_FIGURES 8
#define BENCH_LIST 2048           /* the patch list figures: this many entries ... */
#define BENCH_LIST_BANKS 34       /* ... in this many banks (FACTORY, USER and 32 more) */
#define BENCH_LIST_BOTTOM 15      /* the list's bottom row */
#define BENCH_LINE 96
#define BENCH_PIANO 0x2C          /* the Z key: piano key 0, not held in the sample editor */
#define TICKS_PER_DAY 0x1800B0UL
#define TICK_US 54925UL           /* one BIOS tick (18.2 Hz) in microseconds */
#define DETECT_PAUSE_TICKS 18UL   /* about a second at 18.2 Hz */
#define DOUBLE_CLICK_TICKS 8UL    /* two clicks on one row this close are a double click, about 0.4 s */

#define EXIT_OK 0
#define EXIT_USAGE 1
#define EXIT_IO 2
#define EXIT_DUMP 3
#define EXIT_SCREEN 4   /* /DUMP of a screen this program does not know; the screen check relies on it */

static Settings settings;     /* RBSTUDIO.CFG, read once by the detection log */
static Library patch_lib;     /* the patch list: counted by the checks, read on the splash, kept until exit */
static Detect detect;         /* what the detection log found: the help names the chip and the log */
static Editor editor;
static char last_patch[20];   /* FOLDER\NAME of the patch opened last: the list opens on it */
static char list_msg[80];     /* why the last patch would not open, shown under the list */
static int list_view;         /* the patch list's view (0 All, else a bank), kept for the run */
static ProfLib prof_lib;      /* the Profiles list: read when Game Profiles opens, freed when the list goes back to the menu */
static Library prof_mirror;   /* plib_mirror of prof_lib: the list maths' Library, rebuilt whenever prof_lib is read */
static ProfEd prof_ed;        /* the Profile screen's state */

static void usage(void)
{
    printf("ReBeep Studio %s\n", REBEEP_VERSION);
    printf("Usage: RBSTUDIO [/VIEW:MONO] [/TRACE] [/BENCH] [/DUMP:<screen> /O:<file>]\n");
    printf("  /VIEW:MONO  force the mono view (a monochrome display is noticed without it)\n");
    printf("  /TRACE      log every OPL register write and key event to RBSTUDIO.LOG\n");
    printf("  /BENCH      time the synth screen and the patch list, and write %s\n", BENCH_FILE);
    printf("  /DUMP:name  draw a reference screen with sample data; /O:file receives it\n");
    printf("  /?          show this help\n");
}

/* The BIOS tick count at 0040:006C, read twice because the timer can tick between the two halves. */
static unsigned long bios_ticks(void)
{
    volatile unsigned long __far *ticks = (volatile unsigned long __far *)MK_FP(0x40, 0x6C);
    unsigned long a;
    unsigned long b;

    do {
        a = *ticks;
        b = *ticks;
    } while (a != b);
    return a;
}

/* The hardware the studio took: the chip, the mouse cursor and a resident ReBeep's traps. Runs once, at exit. */
static void release_hardware(void)
{
    static int released;

    if (released) return;
    released = 1;
    jingle_stop();
    if (opl_chip() != 0) opl_shutdown();
    mouse_done();
    rebeep_resume();
}

/* Does the studio have a key press (a make) waiting? Empties the key queue either way. */
static int key_pressed(void)
{
    unsigned event;
    int any = 0;

    while (kbd_next(&event)) {
        if (!(event & KBD_BREAK)) any = 1;
    }
    return any;
}

static void wait_ticks(unsigned long ticks)
{
    unsigned long start = bios_ticks();

    while (bios_ticks() - start < ticks) {
    }
}

static void folder_without_slash(char *out, unsigned len)
{
    const char *dir = dos_program_dir();
    unsigned n = (unsigned)strlen(dir);

    if (n >= len) n = len - 1;
    memcpy(out, dir, n);
    out[n] = '\0';
    if (n > 3 && out[n - 1] == '\\') out[n - 1] = '\0';
    if (out[0] == '\0') strcpy(out, ".");
}

/* The checks, each drawn and logged as it completes. */
static void run_detection(Detect *d)
{
    char path[100];

    memset(d, 0, sizeof *d);
    sprintf(d->log_path, "%.80sRBSTUDIO.LOG", dos_program_dir());
    d->log_ok = log_open(d->log_path) == 0;
    detlog_begin(REBEEP_VERSION);
    scr_flush();

    d->chip = opl_detect();
    if (d->chip != 0) opl_card(d->card, sizeof d->card);
    detlog_line(d, 0);
    scr_flush();

    d->mouse = mouse_init();
    detlog_line(d, 1);
    scr_flush();

    folder_without_slash(d->folder, sizeof d->folder);
    detlog_line(d, 2);
    scr_flush();

    sprintf(path, "%.80sRBSTUDIO.CFG", dos_program_dir());
    d->cfg_state = cfg_load(&settings, path) < 0 ? -1 : settings.present;
    detlog_line(d, 3);
    scr_flush();

    d->patches_ok = lib_open(&patch_lib, dos_program_dir(), cfg_get(&settings, "PATCHES")) == 0;
    d->factory = patch_lib.factory;
    d->user = patch_lib.user;
    d->banks = patch_lib.banks;
    detlog_line(d, 4);
    scr_flush();

    detlog_line(d, 5);
    scr_flush();
}

/* Shows the percentage of the patch library read, when it has changed, and drops the keys pressed meanwhile. */
static void splash_progress(int done, int total, void *arg)
{
    int *shown = (int *)arg;
    int percent = total > 0 ? (int)((long)done * 100L / total) : 100;

    if (percent != *shown) {
        *shown = percent;
        splash_loading(percent);
        scr_flush();
    }
    key_pressed();
}

/* Runs the splash: the art, silent, while the patch library is read behind "Loading patches NN%"; then the jingle, and
   any key to leave. */
static void run_splash(int chip)
{
    int shown = 0;

    splash_draw(REBEEP_VERSION);
    splash_loading(0);
    scr_flush();
    if (detect.patches_ok) lib_load(&patch_lib, splash_progress, &shown);
    key_pressed();
    splash_ready(REBEEP_VERSION);
    scr_flush();
    if (chip != 0) {
        opl_init(chip);
        jingle_start();
    }
    key_pressed();
    while (!key_pressed()) {
        jingle_poll();
        kbd_wait();
    }
    jingle_stop();
}

/* The page of a menu item that is not built yet; Esc goes back. */
static void run_soon(int item)
{
    int back = 0;

    soon_draw(item);
    scr_flush();
    while (!back) {
        unsigned event;

        while (kbd_next(&event)) {
            if (key_lookup(K_MENU, event, key_mods()) == KID_ESC) back = 1;
        }
        if (!back) kbd_wait();
    }
}

/* The list opens on the patch shown, `pos` of the library. */
static void remember_patch(const Library *lib, int pos)
{
    Entry en;

    if (lib_entry(lib, pos - 1) == NULL) return;
    en = *lib_entry(lib, pos - 1);
    sprintf(last_patch, "%s\\%s", en.folder, en.name);
}

/* What the editor asked of the main loop. Returns 1 when the synth screen is left for the list (or, in profile mode, the
   Profile screen). `*full` is set when the action can switch patch or open or close the prompt or the Save dialog, so the
   whole screen is drawn again. */
static int synth_action(Editor *ed, Library *lib, int act, int *full)
{
    char err[80];
    int back;

    if (act == EA_NONE) return 0;
    if (act >= EA_PREV) *full = 1;
    back = editor_act(ed, lib, act, err, sizeof err);
    if (err[0] != '\0') {
        log_line("Cannot open that %s: %s", ed->prof != NULL ? "sound" : "patch", err);
        editor_msg(ed, ed->prof != NULL ? "Cannot open that sound" : "Cannot open that patch", R_WARNING);
    } else if (ed->prof == NULL) {
        remember_patch(lib, ed->pos);
    }
    return back;
}

/* The `parts` of the synth screen, with the help, the unsaved-changes prompt or the Save dialog over it when one is open.
   An overlay is drawn over the whole screen, so `parts` is SD_ALL then. */
static void synth_show(const Editor *ed, unsigned parts)
{
    char what[48];

    synth_redraw(ed, parts);
    if (ed->help != 0) {
        help_detected(what, sizeof what, detect.chip, detect.card);
        help_draw(ed->help, ed->prof != NULL, what, detect.log_path);
    }
    if (ed->prompt) save_draw(ed);
    if (ed->dialog) dialog_draw(ed);
}

static Editor drawn;   /* the Editor as the synth screen last showed it */

/* Draws what the synth screen shows differently from `drawn` (all of it when `full`), flushes, and takes the copy.
   Draws nothing when nothing shown has changed. */
static void synth_refresh(const Editor *ed, int full)
{
    unsigned parts = full ? SD_ALL : synth_parts(&drawn, ed);

    if (parts == 0) return;
    if (ed->help != 0 || ed->prompt || ed->dialog) parts = SD_ALL;
    synth_show(ed, parts);
    scr_flush();
    drawn = *ed;
}

/* A click while the help, the unsaved-changes prompt or the Save dialog is open. Returns the action for editor_act. */
static int overlay_press(Editor *ed, int mx, int my)
{
    if (ed->prompt) {
        int hit = save_hit(mx, my);

        if (hit >= 0 && hit < 3) return EA_PICK + hit;
        return hit < 0 ? EA_PICK + 2 : EA_NONE;
    }
    if (ed->dialog) return editor_dialog_press(ed, dialog_hit(mx, my));
    editor_help(ed, help_hit(mx, my) ? 3 - ed->help : 0);
    return EA_NONE;
}

/* The synth screen of the patch in `ed`: the keys and the mouse edit and play it, PgUp and PgDn switch patch (with Ctrl,
   bank), Ctrl+S saves, Esc goes back to the list. Every queued key and mouse change is taken first, then only the parts
   of the screen that show something different are drawn. On a profile's sound (`ed->prof`) PgUp and PgDn switch sound,
   Ctrl+S saves it into the profile, Esc goes back to the Profile screen, and `lib` is not used. */
static void run_synth(Editor *ed, Library *lib)
{
    int back = 0;
    int full = 1;
    int was_down;
    int dragging = 0;
    int drag_x = 0;
    int mouse_key = -1;
    SynthHit drag;
    int mx;
    int my;

    key_pressed();
    ed->mods = key_mods();
    was_down = mouse_read(&mx, &my) & 1;
    while (!back) {
        unsigned event;
        int down;

        while (kbd_next(&event) && !back) back = synth_action(ed, lib, editor_event(ed, event), &full);

        down = mouse_read(&mx, &my) & 1;
        if (down && !was_down && !back && (ed->help != 0 || ed->prompt || ed->dialog)) {
            back = synth_action(ed, lib, overlay_press(ed, mx, my), &full);
        } else if (down && !was_down && !back) {
            SynthHit hit;

            synth_hit(ed, mx, my, &hit);
            back = synth_action(ed, lib, editor_press(ed, &hit, mx), &full);
            dragging = hit.kind == SH_BAR;
            drag = hit;
            drag_x = mx;
            mouse_key = hit.kind == SH_PIANO ? hit.key : -1;
        } else if (down && dragging && mx != drag_x && !back) {
            editor_bar(ed, drag.k, drag.key, drag.bx, drag.bw, mx, 1);
            drag_x = mx;
        } else if (!down && was_down) {
            if (mouse_key >= 0) editor_key_up(ed, mouse_key);
            mouse_key = -1;
            dragging = 0;
        }
        was_down = down;

        if (!back) {
            synth_refresh(ed, full);
            full = 0;
            kbd_wait();
        }
    }
    editor_release(ed);
}

/* The list's movement that a key's binding makes. */
static int list_move_of(int id)
{
    switch (id) {
    case KID_UP: return LIST_UP;
    case KID_DOWN: return LIST_DOWN;
    case KID_PGUP: return LIST_PGUP;
    case KID_PGDN: return LIST_PGDN;
    case KID_HOME: return LIST_HOME;
    default: return LIST_END;
    }
}

/* Steps `*view` to the next (1) or previous (-1) view: the patch stays selected when the view lists it, else the view's
   first does, and the list starts from its top. */
static void switch_view(int *view, int *sel, int *top, int dir)
{
    *view = list_view_step(&patch_lib, *view, dir);
    *sel = list_view_pick(&patch_lib, *view, *sel);
    *top = 0;
}

static Patch listed;   /* the patch of the list entry last read */

/* Reads patch `sel` of the list into `listed`. Returns 0, or -1 with the reason in `err`. */
static int read_selected(int sel, char *err, unsigned errlen)
{
    static char path[LIB_DIR_LEN + 32];

    if (lib_path(&patch_lib, sel, path, sizeof path) != 0) {
        strncpy(err, "no such patch", errlen - 1);
        err[errlen - 1] = '\0';
        return -1;
    }
    return patch_read(path, &listed, err, errlen);
}

/* Plays patch `sel` of the list at timer count `pitch` (0: middle C). A patch that cannot be read plays nothing: the
   library already logged the files it left out. */
static void play_selected(int sel, unsigned pitch)
{
    char err[40];

    if (opl_chip() == 0) return;
    if (read_selected(sel, err, sizeof err) == 0) preview_start(&listed, pitch, bios_ticks());
}

/* A piano key down: patch `p`'s voice played from KB_LOW as the editor plays a patch's, its octave shifting what is heard.
   `held` has a bit for each key down; a key already down (typematic) is ignored. */
static void piano_down(const Patch *p, int key, unsigned long *held)
{
    int ops;

    if (opl_chip() == 0 || (*held & (1UL << key))) return;
    preview_stop();
    ops = opl_chip() == 3 && p->has4 ? 4 : 2;
    opl_set_voice(ops == 4 ? &p->v4 : &p->v2, ops, p->octave);
    opl_note_on(KB_LOW * 12 + key);
    *held |= 1UL << key;
}

static void piano_up(int key, unsigned long *held)
{
    if (!(*held & (1UL << key))) return;
    opl_note_off(KB_LOW * 12 + key);
    *held &= ~(1UL << key);
}

/* Lets go of every piano key still down. */
static void piano_release(unsigned long *held)
{
    if (*held != 0) opl_all_off();
    *held = 0;
}

/* What a patch list does on Enter or a double click on entry *sel of *view: returns 1 when the list is left. It may move
   *sel and *view, and says why it did not act in list_msg. */
typedef int (*ListOpenFn)(int *view, int *sel, void *arg);

/* The patch list over patch_lib, drawn with `look`: the keys and the mouse move through it, each patch heard at timer
   count `pitch` (0: middle C) as the selection moves, `open` acts on Enter or a double click, Esc leaves. Starts on
   *sel in *view, and leaves them where the list ended. The piano keys play the selected patch from KB_LOW while held;
   moving the selection lets them go. Redraws only after a change. */
static void run_patch_list(int *view, int *sel, const ListLook *look, unsigned pitch, ListOpenFn open_fn, void *arg)
{
    int top = 0;
    int back = 0;
    int redraw = 1;
    int moved = 0;   /* sel changed and the new patch has not played yet */
    unsigned long held = 0;   /* the piano keys down */
    int was_down;
    int last_hit = -1;
    unsigned long last_click = 0;
    int mx;
    int my;

    *sel = list_view_pick(&patch_lib, *view, *sel);
    key_pressed();
    was_down = mouse_read(&mx, &my) & 1;

    while (!back) {
        unsigned event;
        char err[40];
        int open = 0;
        int down;

        while (kbd_next(&event) && !open && !back) {
            int id = key_lookup(K_MENU, event, key_mods());
            int piano = key_piano(event);

            if ((event & KBD_BREAK) && piano >= 0) piano_up(piano, &held);
            switch (id) {
            case KID_UP:
            case KID_DOWN:
            case KID_PGUP:
            case KID_PGDN:
            case KID_HOME:
            case KID_END: {
                int to = list_move(&patch_lib, *view, *sel, list_move_of(id));

                if (to != *sel) {
                    *sel = to;
                    redraw = 1;
                    moved = 1;
                    preview_stop();
                    piano_release(&held);
                }
                break;
            }
            case KID_LEFT:
            case KID_RIGHT:
                switch_view(view, sel, &top, id == KID_RIGHT ? 1 : -1);
                redraw = 1;
                moved = 1;
                preview_stop();
                piano_release(&held);
                break;
            case KID_ENTER:
                open = 1;
                break;
            case KID_ESC:
                back = 1;
                break;
            default:
                if (piano >= 0 && !(event & KBD_BREAK) && !(key_mods() & (MOD_CTRL | MOD_ALT)) && opl_chip() != 0 &&
                    !(held & (1UL << piano)) && read_selected(*sel, err, sizeof err) == 0) {
                    piano_down(&listed, piano, &held);
                    moved = 0;
                }
                break;
            }
        }

        down = mouse_read(&mx, &my) & 1;
        if (down && !was_down && !open && !back) {
            int arrow = list_arrow_at(&patch_lib, *view, mx, my);
            int hit = list_item_at(&patch_lib, *view, top, mx, my);

            if (arrow != 0) {
                switch_view(view, sel, &top, arrow);
                redraw = 1;
                moved = 1;
                preview_stop();
                piano_release(&held);
            }
            if (hit >= 0) {
                unsigned long now = bios_ticks();

                open = hit == last_hit && now - last_click <= DOUBLE_CLICK_TICKS;
                last_hit = open ? -1 : hit;
                last_click = now;
                if (hit != *sel) {
                    *sel = hit;
                    redraw = 1;
                    moved = 1;
                    preview_stop();
                    piano_release(&held);
                }
            }
        }
        was_down = down;

        if (open || back) {
            moved = 0;
            preview_stop();
            piano_release(&held);
        }
        if (open && lib_count(&patch_lib) > 0) {
            back = open_fn(view, sel, arg);
            was_down = mouse_read(&mx, &my) & 1;
            redraw = 1;
        }
        if (redraw && !back) {
            top = list_scroll(&patch_lib, *view, *sel, top);
            list_draw(&patch_lib, *view, *sel, top, list_msg, look);
            scr_flush();
            redraw = 0;
        }
        if (moved && !back) {
            moved = 0;
            play_selected(*sel, pitch);
        }
        preview_poll(bios_ticks());
        if (!back) kbd_wait();
    }
    preview_stop();
    piano_release(&held);
}

/* The patch list's Enter in the Patch Editor: opens the synth screen of entry *sel; the list goes on after it. */
static int open_in_editor(int *view, int *sel, void *arg)
{
    Entry en = *lib_entry(&patch_lib, *sel);

    (void)arg;
    if (editor_load(&editor, &patch_lib, *sel, list_msg, sizeof list_msg) == 0) {
        sprintf(last_patch, "%s\\%s", en.folder, en.name);
        list_msg[0] = '\0';
        run_synth(&editor, &patch_lib);
        *sel = editor.pos - 1;
        *view = list_view_back(&patch_lib, *view, *sel);
    } else {
        log_line("Cannot open %s\\%s: %s", en.folder, en.name, list_msg);
    }
    return 0;
}

/* The Patch Editor: the list of patches, then the synth screen of the one chosen. Esc steps back a level. */
static void run_patch_editor(void)
{
    int sel = 0;
    int found;

    if (!detect.patches_ok) {
        log_line("Patch Editor: the patch list could not be read");
        return;
    }
    if (editor_init() != 0) {
        log_line("Patch Editor: out of memory for the undo history");
        return;
    }
    found = last_patch[0] != '\0' ? lib_find(&patch_lib, last_patch) : -1;
    if (found >= 0) sel = found;
    list_msg[0] = '\0';
    run_patch_list(&list_view, &sel, NULL, 0, open_in_editor, NULL);
    editor_done();
}

/* Reads the profiles and mirrors them for the list maths: when Game Profiles opens and after a save. Returns 0, or -1
   when memory runs out. */
static int profiles_read(void)
{
    if (plib_open(&prof_lib, dos_program_dir(), cfg_get(&settings, "PROFILES")) != 0) return -1;
    return plib_mirror(&prof_lib, &prof_mirror);
}

/* Steps the Profiles list to the next (1) or previous (-1) folder view, as switch_view does for the patch list. */
static void switch_folder(int *view, int *sel, int *top, int dir)
{
    *view = list_view_step(&prof_mirror, *view, dir);
    *sel = list_view_pick(&prof_mirror, *view, *sel);
    *top = 0;
}

static Patch sound_voice;   /* the Profile screen's sound being heard: its far voice, copied near */

typedef struct { ProfEd *pe; int n; } Choosing;

/* Enter on a patch of the choosing list: reads entry *sel into sound `n` of the Profile screen's profile and leaves the
   list. A patch that cannot be read stays on the list with the reason under it. */
static int choose_take(int *view, int *sel, void *arg)
{
    const Choosing *c = (const Choosing *)arg;
    char err[40];

    (void)view;
    if (read_selected(*sel, err, sizeof err) != 0) {
        log_line("Cannot read patch %d: %s", *sel, err);
        sprintf(list_msg, "Cannot read that patch: %.40s", err);
        return 0;
    }
    profed_take(c->pe, c->n, &listed);
    return 1;
}

/* The patch list that chooses sound `n`'s patch from the whole library, in All, opening on the patch the list last
   opened (else its first line); each patch plays at the sound's game pitch as the selection moves. Enter takes the patch
   into the sound, Esc changes nothing. The factory profile the open one started from, when there is one, heads the list
   as a bank of its own while it is open; patch_lib is as it was when this returns. */
static void run_choose(ProfEd *pe, int n)
{
    char path[80];
    char heading[48];
    char name[SOUND_NAME_LEN + 1];
    ListLook look;
    Choosing choosing;
    int view = 0;
    int sel = 0;
    int found;

    if (!detect.patches_ok) {
        strcpy(pe->msg, "There is no patch list");
        pe->msgRole = R_WARNING;
        return;
    }
    _fstrcpy(name, pe->pr.sound[n].name);
    if (pe->factory) sprintf(path, "ReBeep  " "\xAF" "  Game Profiles  " "\xAF" "  %s  " "\xAF" "  %s", pe->from_name, name);
    else sprintf(path, "ReBeep  " "\xAF" "  Game Profiles  " "\xAF" "  %s\\%s  " "\xAF" "  %s", pe->from_folder, pe->from_name, name);
    sprintf(heading, "Choose the patch for %s", name);
    look.path = path;
    look.heading = heading;
    look.choose = 1;
    choosing.pe = pe;
    choosing.n = n;
    origin_add(&patch_lib, pe->pl, profed_origin(pe));
    found = last_patch[0] != '\0' ? lib_find(&patch_lib, last_patch) : -1;
    if (found >= 0) sel = found;
    list_msg[0] = '\0';
    run_patch_list(&view, &sel, &look, pe->pr.sound[n].pitch, choose_take, &choosing);
    lib_origin_drop(&patch_lib);
}

/* Sound `n` at its game pitch (Space). */
static void profile_play(const ProfEd *pe, int n)
{
    _fmemcpy(&sound_voice, &pe->pr.sound[n].voice, sizeof sound_voice);
    preview_start(&sound_voice, pe->pr.sound[n].pitch, bios_ticks());
}

/* Is the focus on a sound? */
static int on_sound(const ProfEd *pe)
{
    return pe->focus >= PF_SOUNDS && pe->focus - PF_SOUNDS < pe->pr.nsounds;
}

/* A piano key down on the Profile screen: sound `n`'s voice, copied near, played by piano_down. */
static void profile_key_down(const ProfEd *pe, int n, int key, unsigned long *held)
{
    if (*held & (1UL << key)) return;
    _fmemcpy(&sound_voice, &pe->pr.sound[n].voice, sizeof sound_voice);
    piano_down(&sound_voice, key, held);
}

/* The patch editor is to open now: Ctrl+E asked for it and no prompt stands between (a gate's save has finished). */
static int edit_ready(void)
{
    return prof_ed.edit != 0 && prof_ed.prompt == PP_NONE;
}

/* The patch editor on the sound Ctrl+E named, the preview and the piano's notes silenced first. The Profile screen then
   shows every sound as the editor left it, and takes the keyboard's state again: its break events went to the editor. */
static void profile_edit(unsigned long *held)
{
    int n = prof_ed.edit - 1;

    prof_ed.edit = 0;
    preview_stop();
    piano_release(held);
    if (editor_init() != 0) {
        log_line("Patch Editor: out of memory for the undo history");
        strcpy(prof_ed.msg, "Out of memory");
        prof_ed.msgRole = R_WARNING;
        return;
    }
    if (editor_open_sound(&editor, &prof_ed, n, opl_chip()) == 0) {
        run_synth(&editor, NULL);
    } else {
        strcpy(prof_ed.msg, "Cannot open that sound");
        prof_ed.msgRole = R_WARNING;
    }
    editor_done();
    prof_ed.mods = key_mods();
    prof_ed.last_make = 0;
}

/* The screen loop's share of action `act` (profed_event's or profed_press's): Space plays, the rest that profed_act knows
   goes to it. After a save the profiles are read again at once. Returns 1 when the screen is left. */
static int profile_step(int act)
{
    char err[80];
    int n = prof_ed.focus - PF_SOUNDS;
    int left;

    if (act == PA_PLAY) {
        if (n >= 0 && n < prof_ed.pr.nsounds) profile_play(&prof_ed, n);
        return 0;
    }
    if (act == PA_NONE || act == PA_CHOOSE) return 0;
    left = profed_act(&prof_ed, &prof_lib, act, err, sizeof err) == 1;
    if (err[0] != '\0') log_line("Profile: %s", err);
    if (prof_ed.relist && profiles_read() != 0) log_line("Game Profiles: out of memory for the profile list");
    return left;
}

/* The Profile screen of entry *sel of the list: the keys and the mouse edit its fields and sounds, Space and the piano play
   the sound selected, Ctrl+S saves, Ctrl+E opens the patch editor on it (once the profile is saved where the gate asks it to
   be), Esc goes back (asking first with changes not saved). Each sound plays at its game pitch as the screen opens and as a
   key or a click moves the selection to it. Returns 0, or -1 with the reason
   in `err` when the profile will not open; the screen is then never entered. After a save the profiles are read again at
   once and *sel follows the saved profile, which may have a new folder or name. Redraws only after a key or a click. */
static int run_profile(int *sel, char *err, unsigned errlen)
{
    unsigned long held = 0;   /* the piano keys down */
    int back = 0;
    int redraw = 1;
    int moved;   /* the selection moved to a sound that has not played yet */
    int was_down;
    int last_hit = -1;
    unsigned long last_click = 0;
    int mx;
    int my;
    char what[48];

    if (profed_open(&prof_ed, &prof_lib, *sel, err, errlen) != 0) return -1;
    help_detected(what, sizeof what, detect.chip, detect.card);
    key_pressed();
    prof_ed.mods = key_mods();
    was_down = mouse_read(&mx, &my) & 1;
    moved = on_sound(&prof_ed);

    while (!back) {
        unsigned event;
        int chose = -1;
        int down;

        while (!edit_ready() && kbd_next(&event) && !back && chose < 0) {
            int piano = key_piano(event);
            int focus = prof_ed.focus;
            int act = profed_event(&prof_ed, event);

            if (event & KBD_BREAK) {
                if (piano >= 0) piano_up(piano, &held);
                continue;
            }
            /* A held piano key's repeats change nothing on screen: its first make drew it. */
            if (act != PA_NONE || piano < 0 || !(held & (1UL << piano)) || profed_typing(&prof_ed)) redraw = 1;
            if (act == PA_NONE && piano >= 0 && !(prof_ed.mods & (MOD_CTRL | MOD_ALT)) && !profed_typing(&prof_ed) &&
                prof_ed.prompt == PP_NONE && !prof_ed.help && prof_ed.focus - PF_SOUNDS < prof_ed.pr.nsounds) {
                profile_key_down(&prof_ed, prof_ed.focus - PF_SOUNDS, piano, &held);
            }
            if (prof_ed.focus != focus || (act != PA_NONE && act != PA_PLAY)) preview_stop();
            if (prof_ed.focus != focus) moved = on_sound(&prof_ed);
            if (act == PA_CHOOSE) chose = prof_ed.focus - PF_SOUNDS;
            else back = profile_step(act);
        }

        down = mouse_read(&mx, &my) & 1;
        if (down && !was_down && !back && chose < 0 && !edit_ready()) {
            redraw = 1;
            if (prof_ed.help) {
                if (!help_hit(mx, my)) prof_ed.help = 0;
            } else {
                ProfHit hit;
                int focus = prof_ed.focus;
                int act;

                profile_hit(&prof_ed, mx, my, &hit);
                act = profed_press(&prof_ed, &hit);
                if (hit.kind == PH_SOUND) {
                    unsigned long now = bios_ticks();

                    if (hit.n == last_hit && now - last_click <= DOUBLE_CLICK_TICKS) chose = hit.n;
                    last_hit = chose >= 0 ? -1 : hit.n;
                    last_click = now;
                } else {
                    last_hit = -1;
                }
                if (prof_ed.focus != focus || act != PA_NONE) preview_stop();
                if (prof_ed.focus != focus) moved = on_sound(&prof_ed);
                back = profile_step(act);
            }
        }
        was_down = down;

        if (chose >= 0 || back) moved = 0;
        if (chose >= 0 && !back) {
            preview_stop();
            run_choose(&prof_ed, chose);
            was_down = mouse_read(&mx, &my) & 1;
            redraw = 1;
        }
        if (edit_ready() && !back) {
            moved = 0;
            profile_edit(&held);
            was_down = mouse_read(&mx, &my) & 1;
            redraw = 1;
        }
        if (redraw && !back) {
            profile_draw(&prof_ed);
            if (prof_ed.help) profile_help(what, detect.log_path);
            scr_flush();
            redraw = 0;
        }
        if (moved && !back) {
            moved = 0;
            piano_release(&held);
            if (on_sound(&prof_ed)) profile_play(&prof_ed, prof_ed.focus - PF_SOUNDS);
        }
        preview_poll(bios_ticks());
        if (!back) kbd_wait();
    }
    preview_stop();
    piano_release(&held);
    if (prof_ed.saved) {
        int at = plib_find(&prof_lib, prof_ed.from_folder, prof_ed.from_name);

        if (at >= 0) *sel = at;
        else if (*sel >= prof_lib.count) *sel = prof_lib.count > 0 ? prof_lib.count - 1 : 0;
    }
    return 0;
}

/* Game Profiles: the list of every profile the studio can see, in All or one folder at a time, then the Profile screen
   of the one chosen. Esc goes back to the menu. */
static void run_profiles(void)
{
    int sel = 0;
    int top = 0;
    int view = 0;
    int back = 0;
    int redraw = 1;
    int help = 0;
    int was_down;
    int last_hit = -1;
    unsigned long last_click = 0;
    int mx;
    int my;
    char what[48];

    list_msg[0] = '\0';
    if (profiles_read() != 0) {
        log_line("Game Profiles: out of memory for the profile list");
        plib_free(&prof_lib);
        lib_free(&prof_mirror);
        return;
    }
    help_detected(what, sizeof what, detect.chip, detect.card);
    key_pressed();
    was_down = mouse_read(&mx, &my) & 1;

    while (!back) {
        unsigned event;
        int open = 0;
        int down;

        while (kbd_next(&event) && !open && !back) {
            int id = key_lookup(help ? K_HELP : K_PROFILES, event, key_mods());

            if (help) {
                if (id == KID_HELP || id == KID_ESC) {
                    help = 0;
                    redraw = 1;
                }
                continue;
            }
            switch (id) {
            case KID_UP:
                sel = list_move(&prof_mirror, view, sel, LIST_UP);
                redraw = 1;
                break;
            case KID_DOWN:
                sel = list_move(&prof_mirror, view, sel, LIST_DOWN);
                redraw = 1;
                break;
            case KID_PGUP:
                sel = list_move(&prof_mirror, view, sel, LIST_PGUP);
                redraw = 1;
                break;
            case KID_PGDN:
                sel = list_move(&prof_mirror, view, sel, LIST_PGDN);
                redraw = 1;
                break;
            case KID_HOME:
                sel = list_move(&prof_mirror, view, sel, LIST_HOME);
                redraw = 1;
                break;
            case KID_END:
                sel = list_move(&prof_mirror, view, sel, LIST_END);
                redraw = 1;
                break;
            case KID_LEFT:
            case KID_RIGHT:
                switch_folder(&view, &sel, &top, id == KID_RIGHT ? 1 : -1);
                redraw = 1;
                break;
            case KID_ENTER:
                open = 1;
                break;
            case KID_ESC:
                back = 1;
                break;
            case KID_HELP:
                help = 1;
                redraw = 1;
                break;
            default:
                break;
            }
        }

        down = mouse_read(&mx, &my) & 1;
        if (down && !was_down && !open && !back) {
            if (help) {
                if (!help_hit(mx, my)) {
                    help = 0;
                    redraw = 1;
                }
            } else {
                int arrow = list_arrow_at(&prof_mirror, view, mx, my);
                int hit = list_item_at(&prof_mirror, view, top, mx, my);

                if (arrow != 0) {
                    switch_folder(&view, &sel, &top, arrow);
                    redraw = 1;
                }
                if (hit >= 0) {
                    unsigned long now = bios_ticks();

                    open = hit == last_hit && now - last_click <= DOUBLE_CLICK_TICKS;
                    last_hit = open ? -1 : hit;
                    last_click = now;
                    if (hit != sel) {
                        sel = hit;
                        redraw = 1;
                    }
                }
            }
        }
        was_down = down;

        if (open && prof_lib.count > 0) {
            char folder[9];
            char name[9];

            _fstrcpy(folder, prof_lib.entries[sel].folder);
            _fstrcpy(name, prof_lib.entries[sel].name);
            if (run_profile(&sel, list_msg, sizeof list_msg) == 0) {
                list_msg[0] = '\0';
                view = list_view_back(&prof_mirror, view, sel);
                was_down = mouse_read(&mx, &my) & 1;
            } else {
                log_line("Cannot open %s\\%s: %s", folder, name, list_msg);
            }
            redraw = 1;
        }
        if (redraw && !back) {
            top = list_scroll(&prof_mirror, view, sel, top);
            plist_draw(&prof_lib, &prof_mirror, view, sel, top, list_msg);
            if (help) plist_help(what, detect.log_path);
            scr_flush();
            redraw = 0;
        }
        if (!back) kbd_wait();
    }
    plib_free(&prof_lib);
    lib_free(&prof_mirror);
}

/* Acts on the chosen item. Returns 1 when the program should end. */
static int menu_choose(int sel)
{
    if (sel == MENU_EXIT) return 1;
    if (sel == MENU_PATCHES) run_patch_editor();
    else if (sel == MENU_PROFILES) run_profiles();
    else run_soon(sel);
    menu_draw(sel);
    scr_flush();
    return 0;
}

static void run_menu(void)
{
    int sel = 0;
    int quit = 0;
    int was_down = 0;

    menu_draw(sel);
    scr_flush();
    mouse_show();
    while (!quit) {
        unsigned event;
        int moved = 0;
        int mx;
        int my;
        int down;

        while (kbd_next(&event) && !quit) {
            switch (key_lookup(K_MENU, event, key_mods())) {
            case KID_UP:
                sel = (sel + MENU_ITEMS - 1) % MENU_ITEMS;
                moved = 1;
                break;
            case KID_DOWN:
                sel = (sel + 1) % MENU_ITEMS;
                moved = 1;
                break;
            case KID_ENTER:
                quit = menu_choose(sel);
                break;
            case KID_ESC:
                quit = 1;
                break;
            default:
                break;
            }
        }

        down = mouse_read(&mx, &my) & 1;
        if (down && !was_down && !quit) {
            int hit = menu_item_at(mx, my);

            if (hit >= 0) {
                sel = hit;
                menu_select(sel);
                scr_flush();
                quit = menu_choose(sel);
            }
        }
        was_down = down;

        if (moved && !quit) {
            menu_select(sel);
            scr_flush();
        }
        if (!quit) kbd_wait();
    }
}

static int run_studio(int mono, int trace)
{
    atexit(release_hardware);
    log_set_trace(trace);
    rebeep_suspend();
    video_init();
    kbd_init();
    dice_seed(bios_ticks());
    role_set_mono(mono || scr_mono());

    run_detection(&detect);
    wait_ticks(DETECT_PAUSE_TICKS);
    run_splash(detect.chip);
    run_menu();

    lib_free(&patch_lib);
    release_hardware();
    dos_restore();
    video_restore();
    return EXIT_OK;
}

/* Draws one reference screen with its sample data and writes the 4000-byte text screen to `out`. */
static int run_dump(const char *screen, const char *out, int mono)
{
    int rc;

    if (!sample_known(screen)) {
        printf("Unknown screen: %s\n", screen);
        return EXIT_SCREEN;
    }
    if (out == NULL) {
        printf("/DUMP needs /O:<file>\n");
        usage();
        return EXIT_USAGE;
    }
    video_init();
    video_set_block_lines(16);
    role_set_mono(mono);   /* the reference screens don't follow the monitor */
    sample_draw(screen);
    scr_flush();
    rc = scr_dump(out);
    video_restore();
    if (rc != 0) {
        printf("Cannot write %s\n", out);
        return EXIT_DUMP;
    }
    return EXIT_OK;
}

/* BIOS ticks since `start`, across midnight. */
static unsigned long ticks_since(unsigned long start)
{
    unsigned long now = bios_ticks();

    return now >= start ? now - start : now + TICKS_PER_DAY - start;
}

static void bench_discard(unsigned reg, unsigned char val)
{
    (void)reg;
    (void)val;
}

/* One call of each figure, on the sample editor: a full redraw; a piano key pressed and released; a value changed (Right
   and Left alternately, so every call changes it); the help opened over the screen. The key figures are the key events
   through the editor and the redraws the loop makes after each. */
static void bench_redraw(void)
{
    synth_draw(&editor);
    scr_flush();
}

static void bench_key(void)
{
    editor_event(&editor, BENCH_PIANO);
    synth_refresh(&editor, 0);
    editor_event(&editor, BENCH_PIANO | KBD_BREAK);
    synth_refresh(&editor, 0);
}

static void bench_value(void)
{
    static int left;
    unsigned event = (left ? 0x4B : 0x4D) | KBD_EXT;

    left = !left;
    editor_event(&editor, event);
    synth_refresh(&editor, 0);
    editor_event(&editor, event | KBD_BREAK);
    synth_refresh(&editor, 0);
}

static void bench_help(void)
{
    editor_help(&editor, 1);
    synth_refresh(&editor, 1);
    editor_help(&editor, 0);
}

/* The patch list figures run over a library of BENCH_LIST entries built in memory, All view, the selection at the end:
   the draw as the list makes it, a click on the bottom row, and a PgDn. */
static Library bench_lib;
static int bench_top;

static int bench_list_build(void)
{
    Entry __far *rows = (Entry __far *)_fmalloc(sizeof(Entry) * BENCH_LIST);
    int i;

    if (rows == NULL) return -1;
    for (i = 0; i < BENCH_LIST; i++) {
        Entry en;
        int bank = (int)((long)i * BENCH_LIST_BANKS / BENCH_LIST);

        memset(&en, 0, sizeof en);
        if (bank == 0) strcpy(en.folder, "FACTORY");
        else if (bank == 1) strcpy(en.folder, "USER");
        else sprintf(en.folder, "B%02d", bank);
        sprintf(en.name, "P%04d", i);
        en.octave = 4;
        rows[i] = en;
    }
    memset(&bench_lib, 0, sizeof bench_lib);
    bench_lib.entries = rows;
    bench_lib.count = BENCH_LIST;
    bench_lib.cap = BENCH_LIST;
    bench_top = list_scroll(&bench_lib, 0, BENCH_LIST - 1, 0);
    return 0;
}

static void bench_list_draw(void)
{
    bench_top = list_scroll(&bench_lib, 0, BENCH_LIST - 1, 0);
    list_draw(&bench_lib, 0, BENCH_LIST - 1, bench_top, NULL, NULL);
    scr_flush();
}

static void bench_list_click(void)
{
    list_item_at(&bench_lib, 0, bench_top, 10, BENCH_LIST_BOTTOM);
}

static void bench_list_page(void)
{
    list_move(&bench_lib, 0, BENCH_LIST - 1, LIST_PGDN);
}

/* Runs `call` for at least BENCH_TICKS from a tick edge and writes a line with the time per call. */
static void bench_time(const char *name, void (*call)(void), char *line)
{
    unsigned long first = bios_ticks();
    unsigned long start;
    unsigned long elapsed;
    unsigned long calls = 0;
    unsigned long us;

    while ((start = bios_ticks()) == first) {
    }
    do {
        call();
        calls++;
        elapsed = ticks_since(start);
    } while (elapsed < BENCH_TICKS);
    us = elapsed * TICK_US / calls;
    sprintf(line, "%-20s %lu.%02lu ms per call (%lu calls in %lu ms)", name, us / 1000UL, us % 1000UL / 10UL, calls,
            elapsed * TICK_US / 1000UL);
}

/* Times the synth screen on the sample editor with the chip silenced, then the patch list: the figures in `lines`, one
   each. */
static void bench_run(char lines[BENCH_FIGURES][BENCH_LINE])
{
    static const struct {
        const char *name;
        int variant;
        void (*call)(void);
    } figure[BENCH_FIGURES] = {
        {"Redraw, 4-OP", 4, bench_redraw}, {"Redraw, 2-OP", 2, bench_redraw}, {"Piano key, 4-OP", 4, bench_key},
        {"Value change, 4-OP", 4, bench_value}, {"Help page 1, 4-OP", 4, bench_help},
        {"List draw, 2048", 4, bench_list_draw}, {"List click, 2048", 4, bench_list_click},
        {"List PgDn, 2048", 4, bench_list_page}
    };
    int i;

    for (i = 0; i < BENCH_FIGURES; i++) {
        sample_editor(&editor, figure[i].variant);
        editor_apply(&editor);
        synth_refresh(&editor, 1);
        bench_time(figure[i].name, figure[i].call, lines[i]);
    }
}

/* The patch library read as the splash does, from the real patches folder: lib_open then lib_load. */
static void bench_library(char *line)
{
    char path[100];
    unsigned long first = bios_ticks();
    unsigned long start;
    unsigned long opened;
    unsigned long loaded;

    sprintf(path, "%.80sRBSTUDIO.CFG", dos_program_dir());
    cfg_load(&settings, path);
    while ((start = bios_ticks()) == first) {
    }
    lib_open(&patch_lib, dos_program_dir(), cfg_get(&settings, "PATCHES"));
    opened = ticks_since(start);
    lib_load(&patch_lib, NULL, NULL);
    loaded = ticks_since(start);
    sprintf(line, "%-20s %lu ms for %d patches (open %lu ms, load %lu ms)", "Library load", loaded * TICK_US / 1000UL,
            lib_count(&patch_lib), opened * TICK_US / 1000UL, (loaded - opened) * TICK_US / 1000UL);
    lib_free(&patch_lib);
}

/* /BENCH: the figures on screen, in the studio's own drawing path, then printed and written to BENCH.TXT. The OPL
   driver runs with a sink that discards its writes, so nothing sounds and the chip is not touched. */
static int run_bench(void)
{
    static char lines[BENCH_FIGURES + 1][BENCH_LINE];
    char head[BENCH_LINE];
    FILE *out;
    int ok = 1;
    int i;

    if (editor_init() != 0) {
        printf("Out of memory for the undo history\n");
        return EXIT_IO;
    }
    opl_sink = bench_discard;
    opl_init(3);
    sample_detect(&detect);
    bench_library(lines[BENCH_FIGURES]);
    video_init();
    role_set_mono(scr_mono());
    if (bench_list_build() != 0) {
        video_restore();
        opl_shutdown();
        editor_done();
        printf("Out of memory for the patch list figures\n");
        return EXIT_IO;
    }
    bench_run(lines);
    lib_free(&bench_lib);
    video_restore();
    opl_shutdown();
    editor_done();

    sprintf(head, "RBSTUDIO %s bench: the synth screen and the patch list, each figure over at least 5 s", REBEEP_VERSION);
    out = fopen(BENCH_FILE, "w");
    printf("%s\n", head);
    if (out != NULL) ok = fprintf(out, "%s\n", head) >= 0;
    for (i = 0; i <= BENCH_FIGURES; i++) {
        printf("%s\n", lines[i]);
        if (out != NULL && ok) ok = fprintf(out, "%s\n", lines[i]) >= 0;
    }
    if (out != NULL && fclose(out) != 0) ok = 0;
    if (out == NULL || !ok) {
        printf("Cannot write %s\n", BENCH_FILE);
        return EXIT_IO;
    }
    return EXIT_OK;
}

/* The text after `prefix` (case-insensitive) when `arg` starts with it, else NULL. */
static const char *option_value(const char *arg, const char *prefix)
{
    size_t n = strlen(prefix);

    return strnicmp(arg, prefix, n) == 0 ? arg + n : NULL;
}

int main(int argc, char **argv)
{
    const char *dump = NULL;
    const char *out = NULL;
    const char *value;
    int bench = 0;
    int trace = 0;
    int mono = 0;
    int i;

    for (i = 1; i < argc; i++) {
        if (stricmp(argv[i], "/?") == 0) {
            usage();
            return EXIT_OK;
        } else if (stricmp(argv[i], "/BENCH") == 0) {
            bench = 1;
        } else if ((value = option_value(argv[i], "/DUMP:")) != NULL && *value != '\0') {
            dump = value;
        } else if ((value = option_value(argv[i], "/O:")) != NULL && *value != '\0') {
            out = value;
        } else if (stricmp(argv[i], "/TRACE") == 0) {
            trace = 1;
        } else if (stricmp(argv[i], "/VIEW:MONO") == 0) {
            mono = 1;
        } else {
            printf("Unknown option: %s\n", argv[i]);
            usage();
            return EXIT_USAGE;
        }
    }

    dos_init(argv[0]);
    if (dump != NULL) return run_dump(dump, out, mono);
    return bench ? run_bench() : run_studio(mono, trace);
}
