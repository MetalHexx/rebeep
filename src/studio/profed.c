/* ReBeep Studio: the Profile screen's logic. No drawing here; the screen reads the ProfEd these functions change.
   SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>

#include "dos.h"
#include "kbd.h"
#include "keys.h"
#include "profed.h"
#include "roles.h"

#define USER_FOLDER "USER"
#define FACTORY_FOLDER "FACTORY"
#define SCAN_BACKSPACE 0x0E
#define NAME_CHARS 8
#define PATH_LEN (LIB_DIR_LEN + 40)
#define MSG_NAME "Name: up to 8 letters, digits, - and _"
#define MSG_FOLDER "Folder: up to 8 letters, digits, - and _"

typedef struct {
    const char *title;
    int count;
    const char *button[3];   /* the last is always Cancel */
} PromptDef;

static const PromptDef PROMPTS[] = {
    {"", 0, {"", "", ""}},
    {"Unsaved changes", 3, {"Save", "Discard", "Cancel"}},
    {"Copy or move?", 3, {"Copy", "Move", "Cancel"}},
    {"Save your copy", 2, {"Save", "Cancel", ""}},
    {"Save your copy first", 2, {"Save", "Cancel", ""}},
    {"Unsaved changes", 2, {"Save", "Cancel", ""}}
};

static char path_a[PATH_LEN];
static Patch taken;
static Patch saved;   /* a sound's patch file as read back, to compare with a taken voice */

static unsigned modifier_bit(unsigned scan)
{
    if (scan == 0x2A || scan == 0x36) return MOD_SHIFT;
    if (scan == 0x1D) return MOD_CTRL;
    if (scan == 0x38) return MOD_ALT;
    return 0;
}

static void set_msg(ProfEd *pe, const char *text, int role)
{
    strncpy(pe->msg, text, sizeof pe->msg - 1);
    pe->msg[sizeof pe->msg - 1] = '\0';
    pe->msgRole = role;
}

static int refuse(ProfEd *pe, const char *text)
{
    set_msg(pe, text, R_WARNING);
    return 1;
}

static void say(ProfEd *pe, int bang, const char *label, const char *value)
{
    SayLine *l = &pe->say[pe->nsay++];

    l->mark = bang ? '!' : ' ';
    sprintf(l->label, "%.15s", label);
    sprintf(l->value, "%.*s", SAY_VALUE_MAX, value);
}

/* "NAME" for ReBeep's own, "FOLDER\NAME" for any other: how /G: and the prompts name a profile. */
static void spec_of(const char *folder, const char *name, char *out)
{
    if (strcmp(folder, FACTORY_FOLDER) == 0) strcpy(out, name);
    else sprintf(out, "%s\\%s", folder, name);
}

/* Drops leading and trailing spaces: both parsers trim a value, so untrimmed ones would not survive a round trip. */
static void trim_title(char *t)
{
    size_t n = strlen(t);
    size_t lead = 0;

    while (n > 0 && t[n - 1] == ' ') t[--n] = '\0';
    while (t[lead] == ' ') lead++;
    if (lead > 0) memmove(t, t + lead, n - lead + 1);
}

/* Works the changed fields out from the fields as they stand against the profile on disk. */
static void marks(ProfEd *pe)
{
    char title[PROF_TITLE_LEN + 1];

    strcpy(title, pe->pr.title);
    trim_title(title);
    pe->changed = (strcmp(pe->pr.folder, pe->from_folder) != 0 ? PFC_FOLDER : 0) |
                  (strcmp(pe->pr.name, pe->from_name) != 0 ? PFC_NAME : 0) |
                  (strcmp(title, pe->from_title) != 0 ? PFC_TITLE : 0);
}

static int reads_factory(const ProfEd *pe)
{
    return pe->factory && strcmp(pe->pr.folder, FACTORY_FOLDER) == 0;
}

/* Is anything but Folder changed: Name, Title or a sound? */
static int others_changed(const ProfEd *pe)
{
    int i;

    if (pe->changed & (PFC_NAME | PFC_TITLE)) return 1;
    for (i = 0; i < pe->pr.nsounds; i++) {
        if (pe->pr.sound[i].changed) return 1;
    }
    return 0;
}

/* After any change: ReBeep's own profile is only ever saved as a copy, so a change to Name, Title or a sound moves Folder
   off FACTORY to USER. */
static void edited(ProfEd *pe)
{
    marks(pe);
    if (reads_factory(pe) && others_changed(pe)) {
        strcpy(pe->pr.folder, USER_FOLDER);
        pe->folder_pick = 0;
        marks(pe);
    }
}

static int folder_count(const ProfEd *pe)
{
    return pe->pl != NULL ? pe->pl->nfolders : 0;
}

static int is_new(const ProfEd *pe)
{
    return pe->folder_pick == folder_count(pe) + 1;
}

/* Finds Folder's choice for the folder as it stands: USER, a listed folder, or else a new one holding that name. */
static void find_pick(ProfEd *pe)
{
    int k;

    pe->folder_pick = 0;
    if (pe->factory && strcmp(pe->pr.folder, FACTORY_FOLDER) == 0) {
        pe->folder_pick = PICK_FACTORY;
        return;
    }
    if (strcmp(pe->pr.folder, USER_FOLDER) == 0) return;
    for (k = 0; k < folder_count(pe); k++) {
        if (_fstrcmp(pe->pl->folders[k], pe->pr.folder) == 0) {
            pe->folder_pick = k + 1;
            return;
        }
    }
    pe->folder_pick = folder_count(pe) + 1;
    strcpy(pe->newfolder, pe->pr.folder);
}

/* After a save, the list is read again: the folder's place in it may have moved or have just come to exist. */
static void sync(ProfEd *pe)
{
    if (!pe->relist) return;
    pe->relist = 0;
    find_pick(pe);
}

static void pick_folder(ProfEd *pe, int pick)
{
    int n = folder_count(pe) + 2;

    pick = (pick % n + n) % n;
    pe->folder_pick = pick;
    if (pick == 0) strcpy(pe->pr.folder, USER_FOLDER);
    else if (pick == n - 1) strcpy(pe->pr.folder, pe->newfolder);
    else _fstrcpy(pe->pr.folder, pe->pl->folders[pick - 1]);
}

/* Left or Right on Folder. ReBeep's own profile offers FACTORY ahead of USER while only Folder differs from the file. */
static void folder_step(ProfEd *pe, int d)
{
    int lo = reads_factory(pe) || (pe->factory && !others_changed(pe)) ? PICK_FACTORY : 0;
    int n = folder_count(pe) + 2 - lo;
    int pick = lo + ((pe->folder_pick - lo + d) % n + n) % n;

    if (pick == PICK_FACTORY) {
        strcpy(pe->pr.folder, FACTORY_FOLDER);
        pe->folder_pick = PICK_FACTORY;
    } else {
        pick_folder(pe, pick);
    }
    edited(pe);
}

/* A typed character or Backspace on the field with the focus. */
static void type_char(ProfEd *pe, unsigned event)
{
    char *s;
    size_t max;
    size_t len;
    char ch = 0;
    int back = (event & KBD_CODE) == SCAN_BACKSPACE && !(event & KBD_EXT) && !(pe->mods & (MOD_CTRL | MOD_ALT));

    if (pe->focus == PF_TITLE) {
        s = pe->pr.title;
        max = PROF_TITLE_LEN;
        ch = key_text_char(event, pe->mods);
    } else if (pe->focus == PF_NAME) {
        s = pe->pr.name;
        max = NAME_CHARS;
        ch = key_name_char(event, pe->mods);
    } else {
        if (!is_new(pe)) return;
        s = pe->newfolder;
        max = NAME_CHARS;
        ch = key_name_char(event, pe->mods);
    }
    len = strlen(s);
    if (back) {
        if (len == 0) return;
        s[len - 1] = '\0';
    } else {
        if (ch == 0 || len >= max) return;
        s[len] = ch;
        s[len + 1] = '\0';
    }
    if (s == pe->newfolder) strcpy(pe->pr.folder, pe->newfolder);
    edited(pe);
}

int profed_typing(const ProfEd *pe)
{
    return pe->focus < PF_SOUNDS;
}

int profed_unsaved(const ProfEd *pe)
{
    int n = 0;
    int i;

    for (i = 0; i < 3; i++) {
        if (pe->changed & (1u << i)) n++;
    }
    for (i = 0; i < pe->pr.nsounds; i++) {
        if (pe->pr.sound[i].changed) n++;
    }
    return n;
}

void profed_load_line(const ProfEd *pe, char *buf, unsigned len)
{
    char text[40];
    char spec[20];

    spec_of(pe->from_folder, pe->from_name, spec);
    sprintf(text, "REBEEP /G:%s", spec);
    strncpy(buf, text, len);
    if (len > 0) buf[len - 1] = '\0';
}

int profed_buttons(const ProfEd *pe)
{
    return PROMPTS[pe->prompt].count;
}

const char *profed_button(const ProfEd *pe, int n)
{
    return n >= 0 && n < PROMPTS[pe->prompt].count ? PROMPTS[pe->prompt].button[n] : NULL;
}

const char *profed_prompt_title(const ProfEd *pe)
{
    return pe->prompt != PP_NONE ? PROMPTS[pe->prompt].title : NULL;
}

static void put_err(char *err, unsigned errlen, const char *text)
{
    strncpy(err, text, errlen);
    if (errlen > 0) err[errlen - 1] = '\0';
}

int profed_open(ProfEd *pe, const ProfLib *pl, int i, char *err, unsigned errlen)
{
    const ProfEntry __far *entry = plib_entry(pl, i);
    char folder[9];
    char name[9];

    err[0] = '\0';
    if (entry == NULL) {
        put_err(err, errlen, "no such profile");
        return -1;
    }
    _fstrcpy(folder, entry->folder);
    _fstrcpy(name, entry->name);
    if (prof_init(&pe->pr) < 0) {
        put_err(err, errlen, "out of memory");
        return -1;
    }
    if (plib_dir(pl, folder, name, path_a, sizeof path_a) < 0) {
        put_err(err, errlen, "the path is too long");
        return -1;
    }
    if (prof_load(&pe->pr, path_a, folder, name, err, errlen) < 0) return -1;
    strcpy(pe->from_folder, folder);
    strcpy(pe->from_name, name);
    strcpy(pe->from_title, pe->pr.title);
    pe->factory = strcmp(folder, FACTORY_FOLDER) == 0;
    pe->focus = pe->pr.nsounds > 0 ? PF_SOUNDS : PF_FOLDER;
    pe->changed = 0;
    pe->pl = pl;
    pe->newfolder[0] = '\0';
    pe->prompt = PP_NONE;
    pe->btn = 0;
    pe->pend = 0;
    pe->move = 0;
    pe->nsay = 0;
    pe->msg[0] = '\0';
    pe->msgRole = R_TEXT;
    pe->help = 0;
    pe->mods = key_mods();
    pe->last_make = 0;
    pe->saved = 0;
    pe->relist = 0;
    pe->edit = 0;
    find_pick(pe);
    return 0;
}

int profed_sound_path(const ProfEd *pe, int n, char *path, unsigned len)
{
    char patch[9];
    size_t at;

    if (n < 0 || n >= pe->pr.nsounds || plib_dir(pe->pl, pe->from_folder, pe->from_name, path, len) < 0) return -1;
    at = strlen(path);
    if (at + sizeof patch + 5 > len) return -1;
    _fstrcpy(patch, pe->pr.sound[n].patch);
    sprintf(path + at, "\\%s.RBP", patch);
    return 0;
}

void profed_set_sound(ProfEd *pe, int n, const Patch *p, int changed)
{
    if (n < 0 || n >= pe->pr.nsounds) return;
    _fmemcpy(&pe->pr.sound[n].voice, p, sizeof *p);
    pe->pr.sound[n].changed = (unsigned char)(changed != 0);
}

/* Does sound `n`'s patch file, re-read, hold the voice `p`? A file that cannot be read counts as different. */
static int is_saved(const ProfEd *pe, int n, const Patch *p)
{
    char err[40];

    if (profed_sound_path(pe, n, path_a, sizeof path_a) != 0 || patch_read(path_a, &saved, err, sizeof err) != 0) return 0;
    return patch_equal(&saved, p);
}

void profed_take(ProfEd *pe, int n, const Patch *p)
{
    int same;

    if (n < 0 || n >= pe->pr.nsounds) return;
    taken = *p;
    _fstrcpy(taken.name, pe->pr.sound[n].patch);
    same = is_saved(pe, n, &taken);
    _fmemcpy(&pe->pr.sound[n].voice, &taken, sizeof taken);
    pe->pr.sound[n].changed = (unsigned char)!same;
    if (!same) edited(pe);
}

const char *profed_origin(const ProfEd *pe)
{
    return pe->factory ? pe->from_name : pe->pr.origin;
}

/* A key while a prompt is open: Left, Right and Tab move the focus, Enter or a button's first letter picks it (the one
   that writes nothing where two share a letter: Cancel), Esc is Cancel. */
static int prompt_key(ProfEd *pe, unsigned event)
{
    int n = profed_buttons(pe);
    int hit = -1;
    char ch;
    int i;

    switch (key_lookup(K_PROMPT, event, pe->mods)) {
    case KID_LEFT: case KID_BTAB: pe->btn = (pe->btn + n - 1) % n; return PA_NONE;
    case KID_RIGHT: case KID_TAB: pe->btn = (pe->btn + 1) % n; return PA_NONE;
    case KID_ENTER: return PA_PICK + pe->btn;
    case KID_ESC: return PA_PICK + n - 1;
    default: break;
    }
    ch = key_name_char(event, pe->mods);
    for (i = 0; ch != 0 && i < n; i++) {
        if (PROMPTS[pe->prompt].button[i][0] == ch && (hit < 0 || i == n - 1)) hit = i;
    }
    return hit >= 0 ? PA_PICK + hit : PA_NONE;
}

int profed_event(ProfEd *pe, unsigned event)
{
    unsigned bit = modifier_bit(event & KBD_CODE);
    int repeat;
    int id;

    sync(pe);
    if (bit != 0) {
        if (event & KBD_BREAK) pe->mods &= ~bit;
        else pe->mods |= bit;
        return PA_NONE;
    }
    if (event & KBD_BREAK) {
        if ((event & ~KBD_BREAK) == pe->last_make) pe->last_make = 0;
        return PA_NONE;
    }
    repeat = event == pe->last_make;
    pe->last_make = event;
    if (pe->prompt != PP_NONE) return prompt_key(pe, event);
    if (pe->help) {
        id = key_lookup(K_HELP, event, pe->mods);
        if (id == KID_HELP || id == KID_ESC) pe->help = 0;
        return PA_NONE;
    }
    pe->msg[0] = '\0';
    id = key_lookup(K_PROFILE, event, pe->mods);
    if (profed_typing(pe) && (id == 0 || id == KID_PLAY)) {
        type_char(pe, event);
        return PA_NONE;
    }
    switch (id) {
    case KID_UP:
        if (pe->focus > PF_FOLDER) pe->focus--;
        break;
    case KID_DOWN:
        if (pe->focus < PF_SOUNDS + pe->pr.nsounds - 1) pe->focus++;
        break;
    case KID_LEFT: case KID_RIGHT:
        if (pe->focus == PF_FOLDER) folder_step(pe, id == KID_RIGHT ? 1 : -1);
        break;
    case KID_ENTER: return pe->focus >= PF_SOUNDS ? PA_CHOOSE : PA_NONE;
    case KID_PLAY: return pe->focus >= PF_SOUNDS && !repeat ? PA_PLAY : PA_NONE;
    case KID_EDIT: return pe->focus >= PF_SOUNDS ? PA_EDIT : PA_NONE;
    case KID_SAVE: return PA_SAVE;
    case KID_ESC: return PA_BACK;
    case KID_HELP: return PA_HELP;
    default: break;
    }
    return PA_NONE;
}

int profed_press(ProfEd *pe, const ProfHit *hit)
{
    sync(pe);
    if (pe->prompt != PP_NONE) {
        if (hit->kind == PH_OUT) return PA_PICK + profed_buttons(pe) - 1;
        if (hit->kind == PH_BUTTON && hit->n >= 0 && hit->n < profed_buttons(pe)) return PA_PICK + hit->n;
        return PA_NONE;
    }
    if (pe->help) return PA_NONE;
    pe->msg[0] = '\0';
    switch (hit->kind) {
    case PH_FOLDER: pe->focus = PF_FOLDER; break;
    case PH_FOLDER_PREV: pe->focus = PF_FOLDER; folder_step(pe, -1); break;
    case PH_FOLDER_NEXT: pe->focus = PF_FOLDER; folder_step(pe, 1); break;
    case PH_NAME: pe->focus = PF_NAME; break;
    case PH_TITLE: pe->focus = PF_TITLE; break;
    case PH_SOUND:
        if (hit->n >= 0 && hit->n < pe->pr.nsounds) pe->focus = PF_SOUNDS + hit->n;
        break;
    default: break;
    }
    return PA_NONE;
}

/* How many sounds other than `n` are changed; `*first` is the first of them. */
static int other_changed(const ProfEd *pe, int n, int *first)
{
    int count = 0;
    int i;

    for (i = 0; i < pe->pr.nsounds; i++) {
        if (i != n && pe->pr.sound[i].changed) {
            if (count == 0) *first = i;
            count++;
        }
    }
    return count;
}

/* The prompt `which` opens with its lines worked out from the fields. */
static void open_prompt(ProfEd *pe, int which, int btn)
{
    char from[20];
    char to[20];
    char text[SAY_VALUE_MAX + 1];
    char sound[SOUND_NAME_LEN + 1];
    char who[SOUND_NAME_LEN + 1];
    int n = pe->edit - 1;
    int other = 0;

    pe->prompt = which;
    pe->btn = btn;
    pe->nsay = 0;
    spec_of(pe->from_folder, pe->from_name, from);
    spec_of(pe->pr.folder, pe->pr.name, to);
    if (n >= 0 && n < pe->pr.nsounds) _fstrcpy(sound, pe->pr.sound[n].name);
    else sound[0] = '\0';
    switch (which) {
    case PP_LEAVE:
        sprintf(text, "\"%s\" is not saved.", pe->from_name);
        say(pe, 0, "", text);
        break;
    case PP_FIRSTCOPY:
        say(pe, 0, "", "The patch editor changes only your own profiles.");
        sprintf(text, "Save your copy, %s\\%s, first?", strcmp(pe->pr.folder, FACTORY_FOLDER) == 0 ? USER_FOLDER : pe->pr.folder,
                pe->pr.name);
        say(pe, 0, "", text);
        break;
    case PP_FIRSTSAVE:
        if (pe->changed == 0 && other_changed(pe, n, &other) == 1) _fstrcpy(who, pe->pr.sound[other].name);
        else strcpy(who, pe->from_name);
        sprintf(text, "\"%s\" is not saved.", who);
        say(pe, 0, "", text);
        sprintf(text, "Save %s first, then edit %s?", pe->from_name, sound);
        say(pe, 0, "", text);
        break;
    case PP_COPYMOVE:
        sprintf(text, "%s, and keep %s", to, from);
        say(pe, 0, "Copy:", text);
        sprintf(text, "%s becomes %s", from, to);
        say(pe, 0, "Move:", text);
        sprintf(text, "REBEEP /G:%s", to);
        say(pe, 0, "To load:", text);
        break;
    default:
        sprintf(text, "%s to %s", from, to);
        say(pe, 0, !pe->factory && pe->move ? "Moves:" : "Copies:", text);
        sprintf(text, "%s, your earlier copy", to);
        say(pe, 1, "Replaces:", text);
        sprintf(text, "REBEEP /G:%s", to);
        say(pe, 0, "To load:", text);
        break;
    }
}

static void close_prompt(ProfEd *pe)
{
    pe->prompt = PP_NONE;
    pe->nsay = 0;
    pe->btn = 0;
}

/* The refusal of a save, if any, as a message; the Title is trimmed here, and the trimmed one is what is kept. Returns 1
   when it is refused. */
static int refused(ProfEd *pe)
{
    size_t n;

    if (!name_valid(pe->pr.name)) return refuse(pe, MSG_NAME);
    if (is_new(pe)) {
        if (!name_valid(pe->newfolder)) return refuse(pe, MSG_FOLDER);
        if (strcmp(pe->newfolder, FACTORY_FOLDER) == 0 || strcmp(pe->newfolder, USER_FOLDER) == 0) {
            return refuse(pe, "Folder: FACTORY and USER are taken");
        }
        if (!prof_folder_valid(pe->newfolder)) return refuse(pe, "Folder: DOS keeps that name");
    }
    if (plib_dir(pe->pl, pe->pr.folder, pe->pr.name, path_a, sizeof path_a - 16) < 0) {
        return refuse(pe, "Name: a DOS device name or too long a path");
    }
    trim_title(pe->pr.title);
    n = strlen(pe->pr.title);
    if (n > PROF_TITLE_LEN || (n == 0 && pe->from_title[0] != '\0')) return refuse(pe, "Title: 1 to 24 characters");
    if (prof_format(&pe->pr, pe->pr.out, PROF_FILE_MAX + 1) < 0) {
        if (n > 0 && pe->pr.head_end == 0 && pe->pr.name_end == pe->pr.name_at) {
            return refuse(pe, "Title: the file has no [PROFILE] header");
        }
        return refuse(pe, "File: over 4,096 bytes");
    }
    return 0;
}

/* The save writes a new place: ReBeep's own profile always, the player's when Folder or Name changed. */
static int copying(const ProfEd *pe)
{
    return pe->factory || (pe->changed & (PFC_FOLDER | PFC_NAME)) != 0;
}

/* 1 when FOLDER\NAME, as the fields stand, already holds a profile. */
static int target_taken(const ProfEd *pe)
{
    size_t n;

    if (plib_dir(pe->pl, pe->pr.folder, pe->pr.name, path_a, sizeof path_a - 16) < 0) return 0;
    n = strlen(path_a);
    sprintf(path_a + n, "\\%s.RBG", pe->pr.name);
    return dos_is_file(path_a);
}

/* A write that failed, with the reason DOS gave. */
static void say_failed(ProfEd *pe)
{
    char text[sizeof pe->msg];

    switch (dos_write_why()) {
    case DOS_WHY_FULL: set_msg(pe, "Disk full", R_WARNING); break;
    case DOS_WHY_PROTECTED: set_msg(pe, "Read-only disk", R_WARNING); break;
    default:
        sprintf(text, "Can't write %s\\%s", pe->pr.folder, pe->pr.name);
        set_msg(pe, text, R_WARNING);
        break;
    }
}

/* Writes the profile as the fields stand: in place, or copied to its new place first (and then, for a move, the old one
   removed). A failure keeps every old file, the marks and the edits, and drops the guarded action. Returns 1 to leave
   (the save was guarding a leave), PA_SAVED, or 0 on failure. */
static int save_write(ProfEd *pe, const ProfLib *pl, char *err, unsigned errlen)
{
    int leave = pe->pend == PA_BACK + 1;
    int copy = copying(pe);
    int move = copy && !pe->factory && pe->move;
    int existed = copy && target_taken(pe);
    unsigned char kept[PROF_SOUNDS];
    char old_spec[20];
    char text[sizeof pe->msg];
    int removed = 1;
    int i;

    close_prompt(pe);
    pe->pend = 0;
    spec_of(pe->from_folder, pe->from_name, old_spec);
    for (i = 0; i < pe->pr.nsounds; i++) kept[i] = pe->pr.sound[i].changed;
    if (copy && plib_copy(pl, pe->from_folder, pe->from_name, pe->pr.folder, pe->pr.name, err, errlen) < 0) {
        say_failed(pe);
        return 0;
    }
    if (plib_dir(pl, pe->pr.folder, pe->pr.name, path_a, sizeof path_a) < 0 || prof_write(&pe->pr, path_a) < 0) {
        for (i = 0; i < pe->pr.nsounds; i++) pe->pr.sound[i].changed = kept[i];
        if (copy && !existed) plib_remove(pl, pe->pr.folder, pe->pr.name);
        say_failed(pe);
        return 0;
    }
    if (move) removed = plib_remove(pl, pe->from_folder, pe->from_name) == 0;
    for (i = 0; i < pe->pr.nsounds; i++) pe->pr.sound[i].changed = 0;
    strcpy(pe->from_folder, pe->pr.folder);
    strcpy(pe->from_name, pe->pr.name);
    strcpy(pe->from_title, pe->pr.title);
    pe->factory = 0;
    pe->changed = 0;
    pe->move = 0;
    pe->saved = 1;
    pe->relist = 1;
    if (removed) {
        spec_of(pe->from_folder, pe->from_name, text);
        sprintf(pe->msg, "Saved %.40s", text);
        pe->msgRole = R_TEXT;
    } else {
        sprintf(text, "Saved, but %.20s stays", old_spec);
        set_msg(pe, text, R_WARNING);
    }
    return leave ? 1 : PA_SAVED;
}

/* The write, or the replace prompt first when the target is taken. */
static int save_target(ProfEd *pe, const ProfLib *pl, char *err, unsigned errlen)
{
    if (copying(pe) && target_taken(pe)) {
        open_prompt(pe, PP_REPLACE, 0);
        return 0;
    }
    return save_write(pe, pl, err, errlen);
}

/* Ctrl+S, or the leave prompt's Save (`guard` is PA_BACK plus 1): the refusals, then Copy or move? for the player's own
   profile with Folder or Name changed, else the write. */
static int save_begin(ProfEd *pe, const ProfLib *pl, int guard, char *err, unsigned errlen)
{
    pe->pend = guard;
    pe->move = 0;
    close_prompt(pe);
    if (refused(pe)) {
        pe->pend = 0;
        return 0;
    }
    if (profed_unsaved(pe) == 0) {
        set_msg(pe, "Nothing to save", R_TEXT);
        pe->pend = 0;
        return 0;
    }
    if (!pe->factory && (pe->changed & (PFC_FOLDER | PFC_NAME))) {
        open_prompt(pe, PP_COPYMOVE, 0);
        return 0;
    }
    return save_target(pe, pl, err, errlen);
}

/* Button `n` of the open prompt. The last button is Cancel and only closes it. */
static int pick(ProfEd *pe, const ProfLib *pl, int n, char *err, unsigned errlen)
{
    int which = pe->prompt;

    if (n < 0 || n >= profed_buttons(pe)) return 0;
    if (n == profed_buttons(pe) - 1) {
        close_prompt(pe);
        pe->pend = 0;
        return 0;
    }
    switch (which) {
    case PP_LEAVE:
        close_prompt(pe);
        pe->pend = 0;
        return n == 0 ? save_begin(pe, pl, PA_BACK + 1, err, errlen) : 1;
    case PP_COPYMOVE:
        pe->move = n == 1;
        close_prompt(pe);
        return save_target(pe, pl, err, errlen);
    case PP_FIRSTCOPY:
        close_prompt(pe);
        if (reads_factory(pe)) {
            strcpy(pe->pr.folder, USER_FOLDER);
            pe->folder_pick = 0;
        }
        marks(pe);
        return save_begin(pe, pl, PA_EDIT + 1, err, errlen);
    case PP_FIRSTSAVE:
        close_prompt(pe);
        return save_begin(pe, pl, PA_EDIT + 1, err, errlen);
    default:
        return save_write(pe, pl, err, errlen);
    }
}

/* Ctrl+E on the sound with the focus: the editor opens now, or the prompt that gets the profile saved first. */
static int edit_begin(ProfEd *pe)
{
    int n = pe->focus - PF_SOUNDS;
    int first = 0;

    if (n < 0 || n >= pe->pr.nsounds) return 0;
    pe->edit = n + 1;
    if (pe->factory) {
        open_prompt(pe, PP_FIRSTCOPY, 0);
        return 0;
    }
    if (pe->changed != 0 || other_changed(pe, n, &first) > 0) {
        open_prompt(pe, PP_FIRSTSAVE, 0);
        return 0;
    }
    return PA_EDIT;
}

int profed_act(ProfEd *pe, const ProfLib *pl, int act, char *err, unsigned errlen)
{
    int r = 0;

    err[0] = '\0';
    pe->pl = pl;
    sync(pe);
    if (act >= PA_PICK) {
        r = pick(pe, pl, act - PA_PICK, err, errlen);
    } else if (pe->prompt != PP_NONE) {
        return 0;
    } else {
        switch (act) {
        case PA_BACK:
            if (profed_unsaved(pe) == 0) return 1;
            open_prompt(pe, PP_LEAVE, 0);
            break;
        case PA_SAVE: r = save_begin(pe, pl, PA_SAVE + 1, err, errlen); break;
        case PA_EDIT: return edit_begin(pe);
        case PA_HELP: pe->help = 1; break;
        default: break;
        }
    }
    if (pe->edit != 0 && pe->prompt == PP_NONE && r != PA_SAVED) pe->edit = 0;
    return r;
}
