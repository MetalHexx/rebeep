/* ReBeep Studio: the screens. Each draws into the back buffer (the caller flushes). The detection log, splash, menu and
   patch list come from .ans art and use the standard view's colour indexes: in the mono view they pass through
   scr_remap_mono() (the role table's mono column is for the mockup screens, the synth screen among them).
   SPDX-License-Identifier: MIT */
#ifndef RBSTUDIO_SCREENS_H
#define RBSTUDIO_SCREENS_H

#include "editor.h"
#include "keys.h"
#include "library.h"
#include "profed.h"
#include "proflib.h"

/* What the detection log reports. */
typedef struct {
    int chip;              /* 0 none, 2 OPL2, 3 OPL3 */
    char card[40];         /* the sound card named by BLASTER, or "" */
    int mouse;             /* a driver answered */
    char folder[80];       /* the program folder, without a trailing backslash */
    int cfg_state;         /* 1 RBSTUDIO.CFG loaded, 0 not found, -1 unreadable */
    int factory, user, banks;   /* the patches counted in FACTORY and USER, the other bank folders */
    int patches_ok;        /* the patch list could be read */
    int log_ok;
    char log_path[96];
} Detect;

#define DETLOG_LINES 6

/* The detection log: clears the screen and draws the header and rule; detlog_line then draws line `n` (0-5, in the
   order Sound chip, Mouse, Program folder, Settings, Patches, Log file) from `d` and writes it to the log. */
void detlog_begin(const char *version);
void detlog_line(const Detect *d, int n);

/* The splash: SPLASH.ANS beside the program, then the version stamped on row 16. A missing file gives a plain splash
   and a log line. splash_loading then shows "Loading patches NN%" (`percent` 0 to 100) in place of the "press any key"
   line; splash_ready draws the splash again, prompt included, without the log line. */
void splash_draw(const char *version);
void splash_loading(int percent);
void splash_ready(const char *version);

/* The menu. menu_draw draws the art (or a plain frame) and the selection `sel`; menu_select redraws only the item rows
   and the About box. menu_item_at gives the item whose row holds cell (x, y), or -1. */
#define MENU_ITEMS 4
#define MENU_PATCHES 0
#define MENU_PROFILES 1
#define MENU_SETTINGS 2
#define MENU_EXIT 3
void menu_draw(int sel);
void menu_select(int sel);
int menu_item_at(int x, int y);

/* The plain "coming soon" page of a menu item. */
void soon_draw(int item);

/* The patch list, in the standard view's indexes (mono: through the shared remap). A view is an int: 0 is All (the
   library grouped by bank, a heading rule per bank), n from 1 is the n-th bank in list order, FACTORY, USER, then the
   others by name; a bank lists its patches with no heading rule. A view the library does not have counts as All. The
   views, selection and `top` are indexes into the one library; `top` is the first line shown, and the body holds
   LIST_ROWS lines (heading rules and entries).
   list_draw draws the list with entry `sel` selected, the view's name, place and patch count in the top border, and
   `msg` under the frame's last row (NULL or "" for none). `look` (NULL: the Patch Editor's) gives the path bar's whole
   text, the heading drawn on row 1 (NULL for none) and, with `choose`, the key bar's `Enter Take` and `Esc Back` in
   place of `Enter Edit` and `Esc Menu`: the list that chooses a sound's patch.
   list_window sets how many lines the body holds, for everything here that measures it (list_draw, list_scroll,
   list_move's pages, list_item_at, list_body): LIST_ROWS, or LIST_ROWS_CHOOSE for the list that chooses a sound's patch,
   which shows one line more. The caller that sets the latter sets LIST_ROWS back when it is done.
   list_scroll gives the `top` that keeps `sel` in view (its bank's heading too, in All, when it is the bank's first);
   list_item_at gives the entry whose row holds cell (x, y), or -1; list_arrow_at gives -1 for a click on the border's
   left arrow, 1 for the right arrow and 0 for any other cell. */
#define LIST_ROWS 12
#define LIST_ROWS_CHOOSE 13
typedef struct { const char *path; const char *heading; int choose; } ListLook;
void list_draw(const Library *lib, int view, int sel, int top, const char *msg, const ListLook *look);
void list_window(int rows);
int list_scroll(const Library *lib, int view, int sel, int top);
int list_item_at(const Library *lib, int view, int top, int x, int y);
int list_arrow_at(const Library *lib, int view, int x, int y);

/* The patch list's pieces, shared with the Profiles list (which draws its own chrome and rows over a mirror of its
   profiles). list_view_size is how many entries `view` lists. list_switcher draws the view switcher at the left of the top
   border and `count_text` ("9 patches") at its right. list_body walks the view's body from line `top`, drawing the folder
   heading rules itself and calling `row` for each entry: its row `y`, index `i` in the library, the entry, whether it is
   `sel`, and `arg`. list_note draws `msg` (NULL or "" for none) in the list's last line. */
typedef void (*ListRowFn)(int y, int i, const Entry *en, int selected, const void *arg);
int list_view_size(const Library *lib, int view);
void list_switcher(const Library *lib, int view, const char *count_text);
void list_body(const Library *lib, int view, int sel, int top, ListRowFn row, const void *arg);
void list_note(const char *msg);

/* The Profiles list, drawn like the patch list over `mirror`, plib_mirror's Library of `pl` (the same views, `sel`, `top`
   and list maths; titles come from `pl` at the same index). `msg` is shown in the list's last line (NULL or "" for none).
   It reads nothing but `pl`, `mirror` and its arguments. */
void plist_draw(const ProfLib *pl, const Library *mirror, int view, int sel, int top, const char *msg);

/* The Profiles list's help over the screen as it is: the HELP_PROFILES table, one page. */
void plist_help(const char *detected, const char *log_path);

/* The Profile screen of `pe`, from its state alone (no disk): the path bar, To load and the unsaved count (or the refusal
   in `msg`), the fields and the sounds with their marks and focus, the legend and the key bar, then the open prompt over
   it. profile_help draws the screen's help over the screen as it is: the HELP_PROFILE table, one page. profile_hit says
   what the cell (x, y) is for a click: with a prompt open, PH_OUT outside its window, PH_BUTTON `n` on a button, else
   PH_NONE; otherwise a field (Folder's arrows too), a sound (`n`) or PH_NONE. */
void profile_draw(const ProfEd *pe);
void profile_help(const char *detected, const char *log_path);
void profile_hit(const ProfEd *pe, int x, int y, ProfHit *h);

/* The views there are (All and a bank each: 1 for an empty library), and the view `dir` (1 or -1) steps from `view`,
   wrapping. */
int list_views(const Library *lib);
int list_view_step(const Library *lib, int view, int dir);

/* The selection after a change of view: `sel` when the view lists it, else the view's first entry. */
int list_view_pick(const Library *lib, int view, int sel);

/* The view to show when the list comes back with `sel` selected: All stays All, a bank view becomes the bank of `sel`. */
int list_view_back(const Library *lib, int view, int sel);

/* The selection after a key, kept inside the view: one entry (LIST_UP, LIST_DOWN), a screenful of lines (LIST_PGUP,
   LIST_PGDN: a heading line counts as a line, and landing on one gives its bank's first entry), or the view's first or
   last entry (LIST_HOME, LIST_END). */
#define LIST_UP 0
#define LIST_DOWN 1
#define LIST_PGUP 2
#define LIST_PGDN 3
#define LIST_HOME 4
#define LIST_END 5
int list_move(const Library *lib, int view, int sel, int how);

/* The synth screen for the variant `e->n` of the patch in the editor, in the role table's colours. It is drawn in
   parts, each owning whole rows (the top bar, the voice block, the parameter grid, the band with the frame's bottom
   edge, the bottom bar) and repainting its own background and frame cells, so one part can be drawn alone over a screen
   that was right for the old state. synth_draw(e) is synth_redraw(e, SD_ALL). */
#define SD_TOP 0x01
#define SD_VOICE 0x02
#define SD_GRID 0x04
#define SD_BAND 0x08
#define SD_BOTTOM 0x10
#define SD_ALL 0x1F
void synth_draw(const Editor *e);
void synth_redraw(const Editor *e, unsigned parts);

/* The parts whose drawing reads a field that differs between the two states, by comparing the fields the drawing reads
   (not `mods`, `last_make` and the like): 0 means the screen is the same. SD_ALL when the variant, the help, the
   unsaved-changes prompt, the Save dialog or what either shows differs. */
unsigned synth_parts(const Editor *before, const Editor *after);

/* What the cell (x, y) of the synth screen is, for a click: the control (the top row's four arrows included), the
   operator, the row, the bar with its extent. It follows the layout synth_draw uses at the current variant. */
void synth_hit(const Editor *e, int x, int y, SynthHit *h);

/* A pill: an operator's number `label` on the colour `col` between half blocks, at (x, y). Returns the column after it. */
int pill_draw(int x, int y, const char *label, int col);

/* The pop-ups. dim_under greys the sound area (rows 1 to 23) so only the pop-up reads as live; window_draw draws a
   window over the columns x0..x1 and rows y0..y1 (the frame included) with its title on the top line, a page text at
   its right (NULL for none) and the shadow below and to the right. */
void dim_under(void);
void window_draw(int x0, int y0, int x1, int y1, const char *title, const char *right);

/* The help over the screen as it is: page 1 (the keys, from HELP_ROWS) or 2 (what the controls mean). `detected` is the
   Detected line (clipped to 34 cells) and `log_path` the log's full path (shortened from the left to 22 characters).
   help_hit says whether the cell (x, y) is inside the window. help_detected composes the Detected line from the chip
   (0, 2 or 3) and the card text opl_card gave: "OPL3 on a Sound Blaster 16 at 220h", "OPL3 at 388h" with no card, or
   "none" with no chip. */
void help_draw(int page, const char *detected, const char *log_path);
int help_hit(int x, int y);
void help_detected(char *out, unsigned len, int chip, const char *card);

/* A one-page help over the screen as it is: `title` on the frame, the key table `rows` (HELP_PROFILES, say) in two columns,
   the Detected and Log line as help_draw gives them, and "F1 or Esc closes" with no page count. */
void help_rows_draw(const char *title, const HelpRow *rows, int count, const char *detected, const char *log_path);

/* The unsaved-changes prompt over the screen as it is: "NAME" is not saved, and the three buttons (Save, Discard, Cancel)
   with the focus on `e->btn`. save_hit gives the button (0 to 2) under the cell (x, y), 3 for the rest of the window, or
   -1 outside it. */
void save_draw(const Editor *e);
int save_hit(int x, int y);

/* The Profile screen's open prompt (Unsaved changes, Copy or move?, Save your copy) over the screen as it is: its title,
   its say lines (one with no label is centred) and its buttons with the focus on `pe->btn`. prompt_hit gives the button
   (0 up) under the cell (x, y), the button count for the rest of the window, or -1 outside it. */
void prompt_draw(const ProfEd *pe);
int prompt_hit(const ProfEd *pe, int x, int y);

/* The Save dialog over the screen as it is: the Name and Bank fields, the lines of `e->dlg` and the buttons (Save lit
   when Enter would save). dialog_hit gives the DH_* of the cell (x, y). */
void dialog_draw(const Editor *e);
int dialog_hit(int x, int y);

/* Sample state for the reference screens: the fixed sample version, the sample detection, a log path of
   C:\REBEEP\RBSTUDIO.LOG, the sample patch list (156 patches in 6 banks, the All view and the KQ4 view), FACTORY\BRASS, 2 of 4 in its bank: the data that makes a dump
   comparable. sample_known says whether `screen` is one of the reference names this program can draw; sample_draw draws
   it into the back buffer. */
const char *sample_version(void);
void sample_detect(Detect *d);

/* The editor the synth-4op and synth-2op reference screens show (`variant` 4 or 2): FACTORY\BRASS, 2 of 4 in its
   bank, edited, an OPL3, C4 and G4 held. */
void sample_editor(Editor *e, int variant);
int sample_known(const char *screen);
void sample_draw(const char *screen);

#endif
