/* The Profile screen's hit test: what each cell is for a click. The fields and Folder's arrows, a sound's row across its
   width, the cells around them, and with a prompt open its buttons (each prompt's own window and button columns), the
   rest of the window and the outside, which hides the screen under it. */
#include <string.h>

#include "testlib.h"
#include "../../src/studio/profed.h"
#include "../../src/studio/screens.h"

static ProfEd pe;

static int kind_at(int x, int y)
{
    ProfHit h;

    profile_hit(&pe, x, y, &h);
    return h.kind;
}

static int n_at(int x, int y)
{
    ProfHit h;

    profile_hit(&pe, x, y, &h);
    return h.n;
}

static void open_prompt(int which)
{
    pe.prompt = which;
}

/* The columns [from, to] of row `y` all hit `kind`, and the cells either side do not. */
static void span_is(int kind, int from, int to, int y, const char *what)
{
    t_checkl(kind_at(from, y), kind, what);
    t_checkl(kind_at(to, y), kind, what);
    t_check(kind_at(from - 1, y) != kind || kind == PH_NONE, what);
    t_check(kind_at(to + 1, y) != kind || kind == PH_NONE, what);
}

int main(void)
{
    int i;

    pe.pr.nsounds = 6;

    t_case("fields");
    span_is(PH_FOLDER, 13, 21, 3, "Folder field");
    span_is(PH_NAME, 34, 42, 3, "Name field");
    span_is(PH_TITLE, 13, 37, 4, "Title field");
    t_checkl(kind_at(5, 3), PH_NONE, "a label is not a field");
    t_checkl(kind_at(43, 3), PH_NONE, "right of Name's field");
    t_checkl(kind_at(38, 4), PH_NONE, "right of Title's field");
    t_checkl(kind_at(20, 2), PH_NONE, "the frame");

    t_case("folder arrows");
    t_checkl(kind_at(11, 3), PH_FOLDER_PREV, "the left arrow");
    t_checkl(kind_at(10, 3), PH_FOLDER_PREV, "a cell left of the left arrow");
    t_checkl(kind_at(23, 3), PH_FOLDER_NEXT, "the right arrow");
    t_checkl(kind_at(24, 3), PH_FOLDER_NEXT, "a cell right of the right arrow");
    t_checkl(kind_at(11, 4), PH_NONE, "the arrow's column on the Title row");

    t_case("sounds");
    for (i = 0; i < 6; i++) {
        t_checkl(kind_at(2, 7 + i), PH_SOUND, "a sound row's first cell");
        t_checkl(n_at(2, 7 + i), i, "which sound");
        t_checkl(kind_at(77, 7 + i), PH_SOUND, "a sound row's last cell");
    }
    t_checkl(kind_at(40, 13), PH_NONE, "the row below the last sound");
    t_checkl(kind_at(40, 6), PH_NONE, "the column heads");
    t_checkl(kind_at(1, 8), PH_NONE, "the frame's left edge");
    t_checkl(kind_at(78, 8), PH_NONE, "the frame's right edge");
    pe.pr.nsounds = 3;
    t_checkl(kind_at(40, 9), PH_SOUND, "the last of three sounds");
    t_checkl(kind_at(40, 10), PH_NONE, "past the last of three sounds");
    pe.pr.nsounds = 6;

    t_case("copy or move prompt");
    open_prompt(PP_COPYMOVE);
    t_checkl(kind_at(27, 14), PH_BUTTON, "Copy's first cell");
    t_checkl(n_at(27, 14), 0, "Copy");
    t_checkl(n_at(32, 14), 0, "Copy's last cell");
    t_checkl(kind_at(33, 14), PH_NONE, "between Copy and Move");
    t_checkl(n_at(35, 14), 1, "Move");
    t_checkl(n_at(40, 14), 1, "Move's last cell");
    t_checkl(n_at(43, 14), 2, "Cancel");
    t_checkl(n_at(50, 14), 2, "Cancel's last cell");
    t_checkl(kind_at(51, 14), PH_NONE, "right of Cancel");
    t_checkl(kind_at(30, 13), PH_NONE, "inside the window, off the buttons' row");
    t_checkl(kind_at(13, 7), PH_NONE, "the window's top left corner");
    t_checkl(kind_at(66, 16), PH_NONE, "the window's bottom right corner");
    t_checkl(kind_at(12, 7), PH_OUT, "left of the window");
    t_checkl(kind_at(67, 10), PH_OUT, "right of the window");
    t_checkl(kind_at(30, 6), PH_OUT, "above the window");
    t_checkl(kind_at(30, 17), PH_OUT, "below the window");
    t_checkl(kind_at(15, 3), PH_OUT, "Folder's field under the prompt");
    t_checkl(kind_at(11, 3), PH_OUT, "Folder's arrow under the prompt");
    t_checkl(kind_at(30, 9), PH_NONE, "a say line");

    t_case("replace prompt");
    open_prompt(PP_REPLACE);
    t_checkl(n_at(31, 14), 0, "Save");
    t_checkl(kind_at(31, 14), PH_BUTTON, "Save is a button");
    t_checkl(n_at(36, 14), 0, "Save's last cell");
    t_checkl(kind_at(37, 14), PH_NONE, "between Save and Cancel");
    t_checkl(n_at(39, 14), 1, "Cancel");
    t_checkl(n_at(46, 14), 1, "Cancel's last cell");
    t_checkl(kind_at(47, 14), PH_NONE, "right of Cancel");
    t_checkl(kind_at(12, 10), PH_OUT, "outside");

    t_case("leave prompt");
    open_prompt(PP_LEAVE);
    t_checkl(n_at(25, 12), 0, "Save");
    t_checkl(n_at(30, 12), 0, "Save's last cell");
    t_checkl(n_at(33, 12), 1, "Discard");
    t_checkl(n_at(41, 12), 1, "Discard's last cell");
    t_checkl(n_at(44, 12), 2, "Cancel");
    t_checkl(n_at(51, 12), 2, "Cancel's last cell");
    t_checkl(kind_at(31, 12), PH_NONE, "between Save and Discard");
    t_checkl(kind_at(31, 14), PH_NONE, "the window's bottom edge");
    t_checkl(kind_at(16, 12), PH_OUT, "left of the window");
    t_checkl(kind_at(31, 15), PH_OUT, "below the window");
    t_checkl(kind_at(27, 7), PH_OUT, "above the window");
    open_prompt(PP_NONE);
    t_checkl(kind_at(27, 12), PH_SOUND, "the sounds again with no prompt");

    return t_done();
}
