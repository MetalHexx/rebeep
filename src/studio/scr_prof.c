/* The Profile screen: a profile's Folder, Name and Title and its sounds, drawn from a ProfEd alone (no disk). Like the lists
   it uses the standard view's colour indexes and, in the mono view, passes every cell through scr_remap_mono(); its prompts
   and help are role-drawn over it.
   SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>

#include "ansi.h"
#include "keys.h"
#include "roles.h"
#include "screens.h"
#include "video.h"

#define FACTORY_FOLDER "FACTORY"
#define COUNT_END 77        /* the unsaved count and the refusal end here */
#define PATH_X 30           /* the profile path on the path bar, after "ReBeep  >  Game Profiles  >  " */
#define FOLDER_Y 3
#define TITLE_Y 4
#define RULE_Y 5
#define HEAD_Y 6
#define SOUND_Y 7           /* the first sound's row */
#define LEFT 2              /* inside the frame */
#define INNER_W 76
#define MARK_X 5
#define NAME_X 7
#define DESC_X 24
#define FOLDER_X 13
#define FOLDER_W 9          /* eight characters and a cursor cell */
#define FOLDER_PREV_X 11
#define FOLDER_NEXT_X 23
#define NAME_FIELD_X 34
#define NAME_W 9
#define TITLE_X 13
#define TITLE_W 25
#define NAME_CHARS 8

#define C_BAR 10
#define C_HEAD 14
#define C_NAME 15
#define C_FRAME 2
#define C_DIM 8
#define C_TEXT 7

/* The key bar: each key on the bar's colour, its label in a box a cell wider each side; the last box runs to the edge. */
static void key_bar(void)
{
    static const char *const KEYS[] = {"\x18\x19", "Enter", "Ctrl+E", "Ctrl+S", "Esc", "F1"};
    static const char *const LABELS[] = {"Choose", "Patch", "Edit", "Save", "Back", "Help"};
    int x = 1;
    int i;

    scr_fill(0, 24, VIDEO_COLS, 1, ' ', C_TEXT, C_FRAME);
    for (i = 0; i < 6; i++) {
        int len = (int)strlen(LABELS[i]);
        int box = i == 5 ? VIDEO_COLS - (x + (int)strlen(KEYS[i]) + 1) : len + 2;

        scr_put(x, 24, KEYS[i], C_NAME, C_FRAME);
        x += (int)strlen(KEYS[i]) + 1;
        scr_fill(x, 24, box, 1, ' ', 0, C_TEXT);
        scr_put(x + 1, 24, LABELS[i], 0, C_TEXT);
        x += box + 1;
    }
}

/* A legend line: the key, its text, and at the right a key group with its text. */
static void legend_row(int y, const char *key, int key_colour, const char *text, const char *group, const char *what)
{
    scr_put(2, y, key, key_colour, 0);
    scr_put(11, y, text, C_DIM, 0);
    scr_put(50, y, group, C_NAME, 0);
    scr_put(57, y, what, C_DIM, 0);
}

/* The path bar, the frame with its sound count, the headings, the legend and the key bar. */
static void chrome(const ProfEd *pe)
{
    char path[24];
    char count[16];
    int len;

    scr_fill(0, 0, VIDEO_COLS, VIDEO_ROWS, ' ', C_TEXT, 0);
    scr_fill(0, 0, VIDEO_COLS, 1, ' ', C_NAME, C_FRAME);
    if (strcmp(pe->from_folder, FACTORY_FOLDER) == 0) strcpy(path, pe->from_name);
    else sprintf(path, "%s\\%s", pe->from_folder, pe->from_name);
    scr_put(1, 0, "ReBeep  " "\xAF" "  Game Profiles  " "\xAF", C_NAME, C_FRAME);
    scr_put(PATH_X, 0, path, C_NAME, C_FRAME);

    scr_box(1, 2, 78, 17, SCR_SINGLE, C_FRAME, 0);
    sprintf(count, pe->pr.nsounds == 1 ? "%d sound" : "%d sounds", pe->pr.nsounds);
    len = (int)strlen(count);
    scr_fill(75 - len, 2, len + 2, 1, ' ', C_FRAME, 0);
    scr_put(76 - len, 2, count, C_TEXT, 0);

    scr_fill(LEFT, RULE_Y, INNER_W, 1, '\xC4', C_FRAME, 0);

    scr_put(4, RULE_Y, " ", C_FRAME, 0);
    scr_put(5, RULE_Y, "Sounds", C_BAR, 0);
    scr_put(11, RULE_Y, " ", C_FRAME, 0);
    scr_put(NAME_X, HEAD_Y, "Sound", C_HEAD, 0);
    scr_put(DESC_X, HEAD_Y, "Plays during", C_HEAD, 0);

    legend_row(20, "*", C_HEAD, "changed, not saved yet", "Z to M", "lower piano keys");
    legend_row(21, "Space", C_BAR, "hear it at its game pitch", "Q to P", "upper piano keys");
    legend_row(22, "\x11 \x10", C_BAR, "pick the folder, on Folder", "F1", "all the keys");
    key_bar();
}

/* Row 1: To load, then at the right the refusal or what a save did, else (the player's own profile only) the count of
   changes not saved. */
static void load_row(const ProfEd *pe)
{
    char load[48];
    char text[48];
    int n = profed_unsaved(pe);
    int colour = C_HEAD;

    scr_put(2, 1, "To load:", C_DIM, 0);
    profed_load_line(pe, load, sizeof load);
    scr_put(11, 1, load, C_NAME, 0);
    if (pe->msg[0] != '\0') {
        strcpy(text, pe->msg);
        colour = role(pe->msgRole);
    } else if (!pe->factory && n > 0) {
        sprintf(text, n == 1 ? "%d change not saved" : "%d changes not saved", n);
    } else {
        return;
    }
    scr_put(COUNT_END + 1 - (int)strlen(text), 1, text, colour, 0);
}

/* A field of `w` cells showing `text`; the focused one takes the bar's colours and, while it takes text, a cursor. */
static void field_draw(int x, int y, int w, int max, const char *text, int focused, int cursor)
{
    char cells[TITLE_W + 1];

    sprintf(cells, "%-*.*s", w, w, text);
    scr_put(x, y, cells, focused ? 0 : C_NAME, focused ? C_BAR : C_DIM);
    if (focused && cursor && (int)strlen(text) < max) scr_put(x + (int)strlen(text), y, "_", 0, SCR_KEEP);
}

/* 1 when Folder's choice is the one a new folder's name is typed on. */
static int new_folder(const ProfEd *pe)
{
    return pe->pl != NULL && pe->folder_pick == pe->pl->nfolders + 1;
}

static void fields_draw(const ProfEd *pe)
{
    int open = pe->prompt != PP_NONE || pe->help;

    scr_put(4, FOLDER_Y, "Folder", C_TEXT, 0);
    scr_put(FOLDER_PREV_X, FOLDER_Y, "\x11", C_BAR, 0);
    field_draw(FOLDER_X, FOLDER_Y, FOLDER_W, NAME_CHARS, pe->pr.folder, pe->focus == PF_FOLDER,
               !open && new_folder(pe));
    scr_put(FOLDER_NEXT_X, FOLDER_Y, "\x10", C_BAR, 0);
    scr_put(28, FOLDER_Y, "Name", C_TEXT, 0);
    field_draw(NAME_FIELD_X, FOLDER_Y, NAME_W, NAME_CHARS, pe->pr.name, pe->focus == PF_NAME, !open);
    scr_put(4, TITLE_Y, "Title", C_TEXT, 0);
    field_draw(TITLE_X, TITLE_Y, TITLE_W, PROF_TITLE_LEN, pe->pr.title, pe->focus == PF_TITLE, !open);
    if (pe->changed & PFC_FOLDER) scr_put(2, FOLDER_Y, "*", C_HEAD, 0);
    if (pe->changed & PFC_NAME) scr_put(26, FOLDER_Y, "*", C_HEAD, 0);
    if (pe->changed & PFC_TITLE) scr_put(2, TITLE_Y, "*", C_HEAD, 0);
}

static void sounds_draw(const ProfEd *pe)
{
    int i;

    for (i = 0; i < pe->pr.nsounds && i < PROF_SOUNDS; i++) {
        const Sound __far *s = &pe->pr.sound[i];
        int selected = pe->focus == PF_SOUNDS + i;
        int y = SOUND_Y + i;
        char name[SOUND_NAME_LEN + 1];
        char desc[SOUND_DESC_LEN + 1];

        _fstrcpy(name, s->name);
        _fstrcpy(desc, s->desc);
        scr_fill(LEFT, y, INNER_W, 1, ' ', selected ? 0 : C_TEXT, selected ? C_BAR : 0);
        if (s->changed) scr_put(MARK_X, y, "*", selected ? 0 : C_HEAD, SCR_KEEP);
        scr_put(NAME_X, y, name, selected ? 0 : C_NAME, SCR_KEEP);
        scr_put(DESC_X, y, desc, selected ? 0 : C_TEXT, SCR_KEEP);
    }
}

void profile_draw(const ProfEd *pe)
{
    chrome(pe);
    load_row(pe);
    fields_draw(pe);
    sounds_draw(pe);
    if (role_mono()) scr_remap_mono();
    if (pe->prompt != PP_NONE) prompt_draw(pe);
}

void profile_help(const char *detected, const char *log_path)
{
    help_rows_draw("Help \xFA" " Profile", HELP_PROFILE, HELP_PROFILE_COUNT, detected, log_path);
}

void profile_hit(const ProfEd *pe, int x, int y, ProfHit *h)
{
    h->kind = PH_NONE;
    h->n = 0;
    if (pe->prompt != PP_NONE) {
        int b = prompt_hit(pe, x, y);

        if (b < 0) h->kind = PH_OUT;
        else if (b < profed_buttons(pe)) {
            h->kind = PH_BUTTON;
            h->n = b;
        }
        return;
    }
    if (y == FOLDER_Y) {
        if (x >= FOLDER_PREV_X - 1 && x <= FOLDER_PREV_X + 1) h->kind = PH_FOLDER_PREV;
        else if (x >= FOLDER_NEXT_X - 1 && x <= FOLDER_NEXT_X + 1) h->kind = PH_FOLDER_NEXT;
        else if (x >= FOLDER_X && x < FOLDER_X + FOLDER_W) h->kind = PH_FOLDER;
        else if (x >= NAME_FIELD_X && x < NAME_FIELD_X + NAME_W) h->kind = PH_NAME;
    } else if (y == TITLE_Y) {
        if (x >= TITLE_X && x < TITLE_X + TITLE_W) h->kind = PH_TITLE;
    } else if (y >= SOUND_Y && y < SOUND_Y + pe->pr.nsounds && x >= LEFT && x < LEFT + INNER_W) {
        h->kind = PH_SOUND;
        h->n = y - SOUND_Y;
    }
}
