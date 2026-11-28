/* ReBeep Studio: the unsaved-changes prompt and the Save dialog, ports of the mockup's gate() and saveBox(), and the
   Profile screen's prompts, which share the prompt window's look and buttons.
   SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>

#include "profed.h"
#include "roles.h"
#include "screens.h"
#include "video.h"

#define BOX_X0 17
#define BOX_X1 62
#define BOX_Y0 8
#define BOX_Y1 14
#define NAME_ROW 10
#define BTN_MAX 3
#define BTN_GAP 2
#define SAY_MARK_DX 3    /* a prompt's say lines, from the window's left edge */
#define SAY_LABEL_DX 5
#define SAY_VALUE_DX 17

static const char *const BTN_TEXT[BTN_MAX] = {"Save", "Discard", "Cancel"};

/* A prompt window: the columns x0..x1 and rows y0..y1, the frame included. Its buttons are on the row two above the
   bottom edge and its lines start two rows below the top. */
typedef struct { int x0, y0, x1, y1; } Box;

static const Box SAVE_BOX = {BOX_X0, BOX_Y0, BOX_X1, BOX_Y1};
static const Box SAY_BOX = {13, 7, 66, 16};
static const Box FIRST_BOX = {14, 8, 65, 15};

static int centered(int len, int width)
{
    int pad = (width - len) / 2;

    return pad < 0 ? 0 : pad;
}

/* The first column of each of the `n` buttons: a space, the text, a space, and BTN_GAP cells after each button (the last
   one too, as the mockup centres them), centred in the box. */
static void layout(const Box *b, const char *const *text, int n, int xs[BTN_MAX])
{
    int total = BTN_GAP * n;
    int x;
    int i;

    for (i = 0; i < n; i++) total += (int)strlen(text[i]) + 2;
    x = b->x0 + 1 + centered(total, b->x1 - b->x0 - 1);
    for (i = 0; i < n; i++) {
        xs[i] = x;
        x += (int)strlen(text[i]) + 2 + BTN_GAP;
    }
}

/* Does typing button `i`'s first letter pick it? Two buttons may share a letter: the first takes it, except that the
   last (Cancel) always does, as the Profile prompts' keys read it. */
static int letter_picks(const char *const *text, int n, int i)
{
    int hit = -1;
    int j;

    for (j = 0; j < n; j++) {
        if (text[j][0] == text[i][0] && (hit < 0 || j == n - 1)) hit = j;
    }
    return hit == i;
}

/* The buttons on the box's button row, button `focus` lit. An unfocused one lights its first letter when typing it picks
   the button. */
static void buttons_draw(const Box *b, const char *const *text, int n, int focus)
{
    int xs[BTN_MAX];
    int y = b->y1 - 2;
    int i;

    layout(b, text, n, xs);
    for (i = 0; i < n; i++) {
        int focused = i == focus;
        int bg = role(focused ? R_FOCUS : R_BUTTON);
        int lit = focused ? R_FOCUSTEXT : letter_picks(text, n, i) ? R_LIT : R_VALUE;
        char first[2];
        char rest[10];

        first[0] = text[i][0];
        first[1] = '\0';
        sprintf(rest, "%s ", text[i] + 1);
        scr_put(xs[i], y, " ", SCR_KEEP, bg);
        scr_put(xs[i] + 1, y, first, role(lit), bg);
        scr_put(xs[i] + 2, y, rest, role(focused ? R_FOCUSTEXT : R_VALUE), bg);
    }
}

/* The button (0 to n - 1) under the cell (x, y), `n` for the rest of the window, -1 outside it. */
static int buttons_hit(const Box *b, const char *const *text, int n, int x, int y)
{
    int xs[BTN_MAX];
    int i;

    if (x < b->x0 || x > b->x1 || y < b->y0 || y > b->y1) return -1;
    if (y != b->y1 - 2) return n;
    layout(b, text, n, xs);
    for (i = 0; i < n; i++) {
        if (x >= xs[i] && x < xs[i] + (int)strlen(text[i]) + 2) return i;
    }
    return n;
}

void save_draw(const Editor *e)
{
    char line[32];

    dim_under();
    window_draw(BOX_X0, BOX_Y0, BOX_X1, BOX_Y1, "Unsaved changes", NULL);
    if (e->prof != NULL) sprintf(line, "\"%.14s\" is not saved.", e->sound_name);
    else sprintf(line, "\"%.8s\" is not saved.", e->p.name);
    scr_put(BOX_X0 + 1 + centered((int)strlen(line), BOX_X1 - BOX_X0 - 1), NAME_ROW, line, role(R_WINDOWTEXT), SCR_KEEP);
    buttons_draw(&SAVE_BOX, BTN_TEXT, BTN_MAX, e->btn);
}

int save_hit(int x, int y)
{
    return buttons_hit(&SAVE_BOX, BTN_TEXT, BTN_MAX, x, y);
}

/* The leave prompt has the unsaved-changes window above; the two that guard the patch editor (centred lines only) a window
   of their own; the other Profile prompts a wider one that holds say lines. A line that would leave no cell before
   the frame (names at their limit) grows that window on both sides, so no name is cut and the frame is never drawn over. */
static Box prompt_box(const ProfEd *pe)
{
    int first = pe->prompt == PP_FIRSTCOPY || pe->prompt == PP_FIRSTSAVE;
    Box b = pe->prompt == PP_LEAVE ? SAVE_BOX : first ? FIRST_BOX : SAY_BOX;
    int room = first ? b.x1 - b.x0 - 3 : b.x1 - b.x0 - SAY_VALUE_DX - 1;
    int grow = 0;
    int i;

    if (pe->prompt == PP_LEAVE) return b;
    for (i = 0; i < pe->nsay; i++) {
        int need = ((int)strlen(pe->say[i].value) - room + 1) / 2;

        if (need > grow) grow = need;
    }
    b.x0 -= grow;
    b.x1 += grow;
    return b;
}

static int prompt_texts(const ProfEd *pe, const char *text[BTN_MAX])
{
    int n = profed_buttons(pe);
    int i;

    for (i = 0; i < n; i++) text[i] = profed_button(pe, i);
    return n;
}

void prompt_draw(const ProfEd *pe)
{
    Box b = prompt_box(pe);
    const char *text[BTN_MAX];
    int n = prompt_texts(pe, text);
    int i;

    dim_under();
    window_draw(b.x0, b.y0, b.x1, b.y1, profed_prompt_title(pe), NULL);
    for (i = 0; i < pe->nsay; i++) {
        const SayLine *l = &pe->say[i];
        int y = b.y0 + 2 + i;
        int colour = role(l->mark == '!' ? R_WARNING : R_WINDOWTEXT);

        if (l->label[0] == '\0') {
            scr_put(b.x0 + 1 + centered((int)strlen(l->value), b.x1 - b.x0 - 1), y, l->value, colour, SCR_KEEP);
            continue;
        }
        if (l->mark == '!') scr_put(b.x0 + SAY_MARK_DX, y, "!", colour, SCR_KEEP);
        scr_put(b.x0 + SAY_LABEL_DX, y, l->label, colour, SCR_KEEP);
        scr_put(b.x0 + SAY_VALUE_DX, y, l->value, colour, SCR_KEEP);
    }
    buttons_draw(&b, text, n, pe->btn);
}

int prompt_hit(const ProfEd *pe, int x, int y)
{
    Box b = prompt_box(pe);
    const char *text[BTN_MAX];
    int n = prompt_texts(pe, text);

    return buttons_hit(&b, text, n, x, y);
}


#define DLG_X0 12
#define DLG_X1 67
#define DLG_Y0 7
#define DLG_Y1 18
#define DLG_LABEL_X 15
#define DLG_FIELD_X 24
#define DLG_FIELD_W 9   /* eight characters and a cursor cell */
#define DLG_NAME_ROW 9
#define DLG_BANK_ROW 10
#define DLG_BANK_PREV_X 22
#define DLG_BANK_NEXT_X 34
#define DLG_HINT_X 36
#define DLG_SAY_ROW 12
#define DLG_SAY_MARK_X 15
#define DLG_SAY_LABEL_X 17
#define DLG_SAY_VALUE_X 29
#define DLG_BTN_ROW 16
#define DLG_BTN_GAP 3

static const char DLG_FOOT[] = " \x18\x19 field   \x11 \x10 bank   Enter saves   Esc cancels ";

/* A field: eight characters and a cursor cell; the focused one takes the focus colours and, while it takes text, shows
   the cursor. */
static void field_draw(int y, const char *text, int focused, int typing)
{
    char cells[DLG_FIELD_W + 1];

    sprintf(cells, "%-*s", DLG_FIELD_W, text);
    scr_put(DLG_FIELD_X, y, cells, role(focused ? R_FOCUSTEXT : R_VALUE), role(focused ? R_FOCUS : R_BUTTON));
    if (focused && typing && strlen(text) < DLG_FIELD_W - 1) {
        scr_put(DLG_FIELD_X + (int)strlen(text), y, "_", role(R_FOCUSTEXT), SCR_KEEP);
    }
}

/* The buttons' first columns: Save, then Cancel, centred in the window as the mockup does. */
static void dlg_buttons(int xs[2])
{
    xs[0] = DLG_X0 + 1 + centered(6 + 8 + DLG_BTN_GAP, DLG_X1 - DLG_X0 - 1);
    xs[1] = xs[0] + 6 + DLG_BTN_GAP;
}

void dialog_draw(const Editor *e)
{
    const SaveDlg *d = &e->dlg;
    int is_new = d->bank == d->banks + 1;
    const char *hint = d->bank == 0 ? "default" : is_new ? "new bank" : "existing bank";
    int xs[2];
    int i;

    dim_under();
    window_draw(DLG_X0, DLG_Y0, DLG_X1, DLG_Y1, "Save", NULL);
    scr_put(DLG_X0 + 1 + centered((int)strlen(DLG_FOOT), DLG_X1 - DLG_X0 - 1), DLG_Y1, DLG_FOOT, role(R_WINDOWACCENT),
            role(R_WINDOW));

    scr_put(DLG_LABEL_X, DLG_NAME_ROW, "Name", role(R_WINDOWTEXT), SCR_KEEP);
    field_draw(DLG_NAME_ROW, d->name, d->field == 0, 1);
    scr_put(DLG_LABEL_X, DLG_BANK_ROW, "Bank", role(R_WINDOWTEXT), SCR_KEEP);
    scr_put(DLG_BANK_PREV_X, DLG_BANK_ROW, "\x11", role(R_WINDOWACCENT), SCR_KEEP);
    field_draw(DLG_BANK_ROW, is_new ? d->newbank : d->folder, d->field == 1, is_new);
    scr_put(DLG_BANK_NEXT_X, DLG_BANK_ROW, "\x10", role(R_WINDOWACCENT), SCR_KEEP);
    scr_put(DLG_HINT_X, DLG_BANK_ROW, hint, role(R_WINDOWTEXT), SCR_KEEP);

    for (i = 0; i < d->nsay; i++) {
        const SayLine *l = &d->say[i];
        int colour = role(l->mark == '!' ? R_WARNING : R_WINDOWTEXT);

        if (l->mark == '!') scr_put(DLG_SAY_MARK_X, DLG_SAY_ROW + i, "!", colour, SCR_KEEP);
        scr_put(DLG_SAY_LABEL_X, DLG_SAY_ROW + i, l->label, colour, SCR_KEEP);
        if (l->value[0] != '\0') scr_put(DLG_SAY_VALUE_X, DLG_SAY_ROW + i, l->value, colour, SCR_KEEP);
    }

    dlg_buttons(xs);
    scr_put(xs[0], DLG_BTN_ROW, " Save ", role(d->ok ? R_FOCUSTEXT : R_TEXT), role(d->ok ? R_FOCUS : R_BUTTON));
    scr_put(xs[1], DLG_BTN_ROW, " Cancel ", role(R_VALUE), role(R_BUTTON));
}

int dialog_hit(int x, int y)
{
    int xs[2];

    if (x < DLG_X0 || x > DLG_X1 || y < DLG_Y0 || y > DLG_Y1) return DH_OUT;
    dlg_buttons(xs);
    if (y == DLG_NAME_ROW && x >= DLG_FIELD_X && x < DLG_FIELD_X + DLG_FIELD_W) return DH_NAME;
    if (y == DLG_BANK_ROW) {
        if (x == DLG_BANK_PREV_X) return DH_LEFT;
        if (x == DLG_BANK_NEXT_X) return DH_RIGHT;
        if (x >= DLG_FIELD_X && x < DLG_FIELD_X + DLG_FIELD_W) return DH_BANK;
    }
    if (y == DLG_BTN_ROW) {
        if (x >= xs[0] && x < xs[0] + 6) return DH_SAVE;
        if (x >= xs[1] && x < xs[1] + 8) return DH_CANCEL;
    }
    return DH_NONE;
}
