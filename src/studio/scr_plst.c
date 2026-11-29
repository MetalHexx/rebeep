/* The Profiles list: the patch list's body walk, switcher and list maths over a mirror of the ProfLib, with its own chrome,
   rows (name and title) and legend. Like the patch list it uses the standard view's colour indexes and, in the mono view,
   passes every cell through scr_remap_mono().
   SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>

#include "ansi.h"
#include "roles.h"
#include "screens.h"
#include "video.h"

#define BODY_Y 4          /* the first list line's row */
#define LEFT 2            /* inside the frame */
#define INNER_W 76
#define NAME_X 7
#define TITLE_X 20

#define C_BAR 10
#define C_HEAD 14
#define C_NAME 15
#define C_FRAME 2
#define C_DIM 8
#define C_TEXT 7

/* One profile: its name, then its title from the ProfLib at the same index. */
static void profile_row(int y, int i, const Entry *en, int selected, const void *arg)
{
    const ProfEntry __far *pe = plib_entry((const ProfLib *)arg, i);
    char title[PROF_TITLE_LEN + 1];

    scr_fill(LEFT, y, INNER_W, 1, ' ', selected ? 0 : C_TEXT, selected ? C_BAR : 0);
    scr_put(NAME_X, y, en->name, selected ? 0 : C_NAME, SCR_KEEP);
    if (pe == NULL) return;
    _fstrcpy(title, pe->title);
    scr_put(TITLE_X, y, title, selected ? 0 : C_TEXT, SCR_KEEP);
}

/* A legend line: the folder's label and text at the left, an example of the /G: option and its text at the right. */
static void legend_row(int y, const char *label, const char *text, const char *spec, const char *what)
{
    scr_put(2, y, label, C_BAR, 0);
    scr_put(11, y, text, C_DIM, 0);
    scr_put(50, y, spec, C_NAME, 0);
    scr_put(63, y, what, C_DIM, 0);
}

/* The path bar, the frame, the headings, the legend and the key line. */
static void chrome(void)
{
    scr_fill(0, 0, VIDEO_COLS, VIDEO_ROWS, ' ', C_TEXT, 0);
    scr_fill(0, 0, VIDEO_COLS, 1, ' ', C_NAME, 2);
    scr_put(1, 0, "ReBeep  " "\xAF" "  Game Profiles  " "\xAF" "  Choose a profile", C_NAME, 2);
    scr_box(1, 2, 78, 17, SCR_SINGLE, C_FRAME, 0);
    scr_put(NAME_X, 3, "Name", C_HEAD, 0);
    scr_put(TITLE_X, 3, "Title", C_HEAD, 0);

    legend_row(20, "FACTORY", "ships with ReBeep, never changed", "/G:NAME", "ReBeep's own");
    legend_row(21, "USER", "your own profiles, the default", "/G:USER\\NAME", "yours");
    legend_row(22, "folders", "your other folders", "/G:HEXX\\NAME", "another folder");

    scr_fill(0, 24, VIDEO_COLS, 1, ' ', C_TEXT, 2);
    scr_put(1, 24, "\x18\x19", C_NAME, 2);
    scr_put(4, 24, "PgUp", C_NAME, 2);
    scr_put(9, 24, "PgDn", C_NAME, 2);
    scr_put(14, 24, "Home", C_NAME, 2);
    scr_put(19, 24, "End", C_NAME, 2);
    scr_fill(23, 24, 8, 1, ' ', 0, C_TEXT);
    scr_put(24, 24, "Choose", 0, C_TEXT);
    scr_put(32, 24, "\x11\x10", C_NAME, 2);
    scr_fill(35, 24, 8, 1, ' ', 0, C_TEXT);
    scr_put(36, 24, "Folder", 0, C_TEXT);
    scr_put(44, 24, "Enter", C_NAME, 2);
    scr_fill(50, 24, 6, 1, ' ', 0, C_TEXT);
    scr_put(51, 24, "Open", 0, C_TEXT);
    scr_put(57, 24, "Esc", C_NAME, 2);
    scr_fill(61, 24, 19, 1, ' ', 0, C_TEXT);
    scr_put(62, 24, "Menu", 0, C_TEXT);
}

void plist_draw(const ProfLib *pl, const Library *mirror, int view, int sel, int top, const char *msg)
{
    char count[24];
    int n = list_view_size(mirror, view);

    chrome();
    if (pl->count == 0) scr_put(NAME_X, BODY_Y + 1, "No profiles found.", C_TEXT, 0);
    sprintf(count, n == 1 ? "%d profile" : "%d profiles", n);
    list_switcher(mirror, view, count);
    list_body(mirror, view, sel, top, profile_row, pl);
    list_note(msg);
    if (role_mono()) scr_remap_mono();
}

void plist_help(const char *detected, const char *log_path)
{
    help_rows_draw("Help \xFA" " Game Profiles", HELP_PROFILES, HELP_PROFILES_COUNT, detected, log_path);
}
