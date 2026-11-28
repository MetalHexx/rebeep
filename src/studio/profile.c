/* SPDX-License-Identifier: MIT */
#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "dos.h"
#include "library.h"
#include "profile.h"

#define EOL "\r\n"
#define PITCH_MAX 65535UL

typedef const char __far *Text;

enum { SEC_NONE, SEC_PROFILE, SEC_PLAYS, SEC_SOUND, SEC_OTHER };   /* SEC_PLAYS: a [RULE] or an [EFFECT] */
enum { HAS_PATCH = 1, HAS_NAME = 2, HAS_DESC = 4, HAS_PITCH = 8 };

/* The parse in progress, static because the stack is 2 KB: the patches played so far and the [SOUND] being read. */
static struct {
    char played[PROF_SOUNDS][9];
    int nplayed;
    int in_sound;
    int line;       /* the [SOUND]'s header line */
    unsigned seen;  /* HAS_* of the keys it has had */
    char patch[9];
    char name[SOUND_NAME_LEN + 1];
    char desc[SOUND_DESC_LEN + 1];
    unsigned pitch;
} ps;

static Patch near_voice;   /* patch_read and patch_write take near pointers: a far voice passes through this */
static char file_path[LIB_DIR_LEN + 40];
static char inserted[2 + 5 + PROF_TITLE_LEN + 2 + 1];

static int fail(char *err, unsigned errlen, int line, const char *fmt, ...)
{
    char msg[80];
    va_list args;
    int at = 0;

    if (err == NULL || errlen == 0) return -1;
    if (line > 0) at = sprintf(msg, "line %d: ", line);
    va_start(args, fmt);
    vsnprintf(msg + at, sizeof msg - at, fmt, args);
    va_end(args);
    strncpy(err, msg, errlen - 1);
    err[errlen - 1] = '\0';
    return -1;
}

static int is_blank(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

static char upper(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c;
}

/* Trims spaces, tabs and CRs from both ends of the span [*s, *e). */
static void trim(Text *s, Text *e)
{
    while (*s < *e && is_blank(**s)) (*s)++;
    while (*e > *s && is_blank((*e)[-1])) (*e)--;
}

/* Is the span `word` (upper case), in any case? */
static int span_is(Text s, Text e, const char *word)
{
    while (s < e && *word != '\0') {
        if (upper(*s) != *word) return 0;
        s++;
        word++;
    }
    return s == e && *word == '\0';
}

/* The next line of text[*pos, len), trimmed, as [*s, *e); *pos moves past its LF. Returns 0 at the end of the text. */
static int next_line(Text text, unsigned len, unsigned *pos, Text *s, Text *e)
{
    unsigned at = *pos;
    unsigned end = at;

    if (at >= len) return 0;
    while (end < len && text[end] != '\n') end++;
    *pos = end + 1;
    *s = text + at;
    *e = text + end;
    trim(s, e);
    return 1;
}

/* A KEY=VALUE line [s, e) as the trimmed key and value. Returns 0 when there is no '='. */
static int split_kv(Text s, Text e, Text *ks, Text *ke, Text *vs, Text *ve)
{
    Text eq;

    for (eq = s; eq < e && *eq != '='; eq++) {}
    if (eq == e) return 0;
    *ks = s;
    *ke = eq;
    *vs = eq + 1;
    *ve = e;
    trim(ks, ke);
    trim(vs, ve);
    return 1;
}

/* The section a header line [s, e) opens, or -1 when it does not end in ']'. */
static int header_kind(Text s, Text e)
{
    if (e[-1] != ']') return -1;
    s++;
    e--;
    trim(&s, &e);
    if (span_is(s, e, "PROFILE")) return SEC_PROFILE;
    if (span_is(s, e, "RULE") || span_is(s, e, "EFFECT")) return SEC_PLAYS;
    if (span_is(s, e, "SOUND")) return SEC_SOUND;
    return SEC_OTHER;
}

/* A Title: 1 to PROF_TITLE_LEN characters, none below 20h or 7Fh, as ReBeep's reader takes a NAME. */
static int title_ok(Text s, unsigned n)
{
    unsigned i;

    if (n == 0 || n > PROF_TITLE_LEN) return 0;
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];

        if (c < 0x20 || c == 0x7F) return 0;
    }
    return 1;
}

/* A count as ReBeep's get_word reads one: decimal digits, or hex digits and a trailing H, in any case, leading zeros
   allowed. Returns 1 to 65535, or 0 for anything else: a zero, an empty span, a bad digit, a value over 65535. */
static unsigned count_value(Text s, Text e)
{
    unsigned long v = 0;
    unsigned base = 10;

    if (s < e && upper(e[-1]) == 'H') {
        base = 16;
        e--;
    }
    if (s == e) return 0;
    for (; s < e; s++) {
        char c = upper(*s);
        unsigned digit;

        if (c >= '0' && c <= '9') digit = (unsigned)(c - '0');
        else if (c >= 'A' && c <= 'F') digit = (unsigned)(c - 'A' + 10);
        else return 0;
        if (digit >= base) return 0;
        v = v * base + digit;
        if (v > PITCH_MAX) return 0;
    }
    return (unsigned)v;
}

static void copy_text(Text s, Text e, char *out)
{
    unsigned n = (unsigned)(e - s);

    _fmemcpy(out, s, n);
    out[n] = '\0';
}

/* A patch name as a profile names one: a valid name in any case, made upper case into `out` (9 bytes). */
static int patch_name(Text s, Text e, char *out)
{
    unsigned n = (unsigned)(e - s);

    if (n == 0 || n > 8) return 0;
    copy_text(s, e, out);
    strupr(out);
    return name_valid(out);
}

/* Notes that the profile plays the patch named by [s, e). */
static int add_played(Text s, Text e, int line, char *err, unsigned errlen)
{
    char name[9];
    int i;

    if (!patch_name(s, e, name)) return fail(err, errlen, line, "not a patch name");
    for (i = 0; i < ps.nplayed; i++) {
        if (strcmp(ps.played[i], name) == 0) return 0;
    }
    if (ps.nplayed == PROF_SOUNDS) return fail(err, errlen, line, "more than %d patches", PROF_SOUNDS);
    strcpy(ps.played[ps.nplayed++], name);
    return 0;
}

static int once(unsigned bit, const char *key, int line, char *err, unsigned errlen)
{
    if (ps.seen & bit) return fail(err, errlen, line, "[SOUND] %s is given twice", key);
    ps.seen |= bit;
    return 0;
}

/* One KEY=VALUE line of a [SOUND]. Unknown keys are skipped. */
static int sound_key(Text ks, Text ke, Text vs, Text ve, int line, char *err, unsigned errlen)
{
    unsigned n = (unsigned)(ve - vs);

    if (span_is(ks, ke, "PATCH")) {
        if (once(HAS_PATCH, "PATCH", line, err, errlen) < 0) return -1;
        if (!patch_name(vs, ve, ps.patch)) return fail(err, errlen, line, "[SOUND] PATCH is not a patch name");
    } else if (span_is(ks, ke, "NAME")) {
        if (once(HAS_NAME, "NAME", line, err, errlen) < 0) return -1;
        if (n < 1 || n > SOUND_NAME_LEN) return fail(err, errlen, line, "[SOUND] NAME is not 1 to %d characters", SOUND_NAME_LEN);
        copy_text(vs, ve, ps.name);
    } else if (span_is(ks, ke, "DESCRIPTION")) {
        if (once(HAS_DESC, "DESCRIPTION", line, err, errlen) < 0) return -1;
        if (n > SOUND_DESC_LEN) return fail(err, errlen, line, "[SOUND] DESCRIPTION is over %d characters", SOUND_DESC_LEN);
        copy_text(vs, ve, ps.desc);
    } else if (span_is(ks, ke, "PITCH")) {
        if (once(HAS_PITCH, "PITCH", line, err, errlen) < 0) return -1;
        ps.pitch = count_value(vs, ve);
        if (ps.pitch == 0) return fail(err, errlen, line, "[SOUND] PITCH is not a count from 1 to 65535");
    }
    return 0;
}

/* One KEY=VALUE line of section `sec`: the Title, the patches played, or a [SOUND]'s keys. */
static int take_key(Profile *pr, int sec, Text ks, Text ke, Text vs, Text ve, int line, char *err, unsigned errlen)
{
    if (sec == SEC_PROFILE) {
        if (span_is(ks, ke, "NAME")) {
            if (pr->title[0] != '\0') return fail(err, errlen, line, "[PROFILE] NAME is given twice");
            if (!title_ok(vs, (unsigned)(ve - vs))) {
                return fail(err, errlen, line, "[PROFILE] NAME is not 1 to %d characters", PROF_TITLE_LEN);
            }
            copy_text(vs, ve, pr->title);
        } else if (span_is(ks, ke, "ORIGIN")) {
            if (pr->origin[0] == '\0' && !patch_name(vs, ve, pr->origin)) pr->origin[0] = '\0';
        } else if (span_is(ks, ke, "DEFAULT")) {
            return add_played(vs, ve, line, err, errlen);
        }
    } else if (sec == SEC_PLAYS) {
        if (span_is(ks, ke, "PATCH")) return add_played(vs, ve, line, err, errlen);
    } else if (sec == SEC_SOUND) {
        return sound_key(ks, ke, vs, ve, line, err, errlen);
    }
    return 0;
}

/* Lists the [SOUND] that has just ended, if one was being read. */
static int end_sound(Profile *pr, char *err, unsigned errlen)
{
    Sound __far *sd;
    char other[9];
    int i;

    if (!ps.in_sound) return 0;
    ps.in_sound = 0;
    if (!(ps.seen & HAS_PATCH)) return fail(err, errlen, ps.line, "[SOUND] has no PATCH");
    for (i = 0; i < pr->nsounds; i++) {
        _fstrcpy(other, pr->sound[i].patch);
        if (strcmp(other, ps.patch) == 0) return fail(err, errlen, ps.line, "[SOUND] %s is given twice", ps.patch);
    }
    if (pr->nsounds == PROF_SOUNDS) return fail(err, errlen, ps.line, "more than %d [SOUND] sections", PROF_SOUNDS);
    sd = &pr->sound[pr->nsounds++];
    _fmemset(sd, 0, sizeof *sd);
    _fstrcpy(sd->patch, ps.patch);
    _fstrcpy(sd->name, (ps.seen & HAS_NAME) ? ps.name : ps.patch);
    _fstrcpy(sd->desc, ps.desc);
    sd->pitch = ps.pitch;
    sd->described = 1;
    _fstrcpy(sd->voice.name, ps.patch);
    return 0;
}

/* Finds where the Title lives in the text: the end of the [PROFILE] header's line, and the value of the section's first
   NAME=. */
static void locate_title(Text text, unsigned len, Profile *pr)
{
    unsigned pos = 0;
    int in_profile = 0;
    Text s, e, ks, ke, vs, ve;

    pr->head_end = 0;
    pr->name_at = 0;
    pr->name_end = 0;
    while (next_line(text, len, &pos, &s, &e)) {
        if (s == e || *s == ';') continue;
        if (*s == '[') {
            if (in_profile) return;
            if (header_kind(s, e) == SEC_PROFILE) {
                in_profile = 1;
                pr->head_end = pos < len ? pos : len;
            }
        } else if (in_profile && split_kv(s, e, &ks, &ke, &vs, &ve) && span_is(ks, ke, "NAME")) {
            pr->name_at = (unsigned)(vs - text);
            pr->name_end = (unsigned)(ve - text);
            return;
        }
    }
}

static int played(const char *patch)
{
    int i;

    for (i = 0; i < ps.nplayed; i++) {
        if (strcmp(ps.played[i], patch) == 0) return 1;
    }
    return 0;
}

int prof_parse(const char __far *text, unsigned len, Profile *pr, char *err, unsigned errlen)
{
    unsigned pos = 0;
    int line = 0;
    int sec = SEC_NONE;
    int seen_profile = 0;
    char patch[9];
    Text s, e, ks, ke, vs, ve;
    int i;
    int j;

    if (len > PROF_FILE_MAX) return fail(err, errlen, 0, "file is over %d bytes", PROF_FILE_MAX);
    pr->nsounds = 0;
    pr->title[0] = '\0';
    pr->origin[0] = '\0';
    ps.nplayed = 0;
    ps.in_sound = 0;

    while (next_line(text, len, &pos, &s, &e)) {
        line++;
        if (s == e || *s == ';') continue;
        if (*s == '[') {
            sec = header_kind(s, e);
            if (sec < 0) return fail(err, errlen, line, "bad section header");
            if (end_sound(pr, err, errlen) < 0) return -1;
            if (sec == SEC_PROFILE) {
                if (seen_profile) return fail(err, errlen, line, "[PROFILE] is given twice");
                seen_profile = 1;
            } else if (sec == SEC_SOUND) {
                ps.in_sound = 1;
                ps.line = line;
                ps.seen = 0;
                ps.patch[0] = ps.name[0] = ps.desc[0] = '\0';
                ps.pitch = 0;
            }
        } else if (split_kv(s, e, &ks, &ke, &vs, &ve)) {
            if (take_key(pr, sec, ks, ke, vs, ve, line, err, errlen) < 0) return -1;
        }
    }
    if (end_sound(pr, err, errlen) < 0) return -1;
    if (!seen_profile) return fail(err, errlen, 0, "no [PROFILE] section");

    for (i = 0; i < pr->nsounds; i++) {
        _fstrcpy(patch, pr->sound[i].patch);
        if (!played(patch)) return fail(err, errlen, 0, "[SOUND] %s: not a patch this profile plays", patch);
    }
    for (i = 0; i < ps.nplayed; i++) {
        Sound __far *sd;

        for (j = 0; j < pr->nsounds; j++) {
            _fstrcpy(patch, pr->sound[j].patch);
            if (strcmp(patch, ps.played[i]) == 0) break;
        }
        if (j < pr->nsounds) continue;
        sd = &pr->sound[pr->nsounds++];
        _fmemset(sd, 0, sizeof *sd);
        _fstrcpy(sd->patch, ps.played[i]);
        _fstrcpy(sd->name, ps.played[i]);
        _fstrcpy(sd->voice.name, ps.played[i]);
    }
    locate_title(text, len, pr);
    return 0;
}

/* file_path = <dir>\<name><ext>. Returns 0, or -1 when it does not fit. */
static int file_in(const char *dir, const char *name, const char *ext)
{
    int n = snprintf(file_path, sizeof file_path, "%s\\%s%s", dir, name, ext);

    return (n < 0 || (unsigned)n >= sizeof file_path) ? -1 : 0;
}

int prof_init(Profile *pr)
{
    if (pr->sound == NULL) pr->sound = (Sound __far *)_fmalloc(sizeof(Sound) * PROF_SOUNDS);
    if (pr->text == NULL) pr->text = (char __far *)_fmalloc(PROF_FILE_MAX + 1);
    if (pr->out == NULL) pr->out = (char __far *)_fmalloc(PROF_FILE_MAX + 1);
    if (pr->sound == NULL || pr->text == NULL || pr->out == NULL) {
        prof_free(pr);
        return -1;
    }
    return 0;
}

void prof_free(Profile *pr)
{
    if (pr->sound != NULL) _ffree(pr->sound);
    if (pr->text != NULL) _ffree(pr->text);
    if (pr->out != NULL) _ffree(pr->out);
    memset(pr, 0, sizeof *pr);
}

int prof_load(Profile *pr, const char *dir, const char *folder, const char *name, char *err, unsigned errlen)
{
    char reason[80];
    char patch[9];
    long n;
    int i;

    if (!name_valid(folder) || !name_valid(name)) return fail(err, errlen, 0, "not a valid profile name");
    if (file_in(dir, name, ".RBG") < 0) return fail(err, errlen, 0, "%s.RBG: the path is too long", name);
    n = dos_read_far(file_path, pr->text, PROF_FILE_MAX + 1);
    if (n < 0) return fail(err, errlen, 0, "%s.RBG cannot be read", name);
    pr->len = (unsigned)n;
    strcpy(pr->folder, folder);
    strcpy(pr->name, name);
    if (prof_parse(pr->text, pr->len, pr, reason, sizeof reason) < 0) {
        return fail(err, errlen, 0, strncmp(reason, "line ", 5) == 0 ? "%s.RBG %s" : "%s.RBG: %s", name, reason);
    }
    for (i = 0; i < pr->nsounds; i++) {
        _fstrcpy(patch, pr->sound[i].patch);
        if (file_in(dir, patch, ".RBP") < 0) return fail(err, errlen, 0, "%s.RBP: the path is too long", patch);
        if (patch_read(file_path, &near_voice, err, errlen) < 0) return -1;
        _fmemcpy(&pr->sound[i].voice, &near_voice, sizeof near_voice);
    }
    return 0;
}

int prof_format(const Profile *pr, char __far *out, unsigned outmax)
{
    unsigned n = (unsigned)strlen(pr->title);
    unsigned at = pr->len;
    unsigned end = pr->len;
    unsigned put = 0;
    unsigned total;

    if (n > 0 && !title_ok(pr->title, n)) return -1;
    if (pr->name_end > pr->name_at) {
        if (n == 0) return -1;
        at = pr->name_at;
        end = pr->name_end;
        memcpy(inserted, pr->title, n);
        put = n;
    } else if (n > 0) {
        if (pr->head_end == 0) return -1;
        at = end = pr->head_end;
        if (pr->text[at - 1] != '\n') {
            memcpy(inserted, EOL, 2);
            put = 2;
        }
        put += (unsigned)sprintf(inserted + put, "NAME=%s" EOL, pr->title);
    }
    total = at + put + (pr->len - end);
    if (total > PROF_FILE_MAX || total > outmax) return -1;
    _fmemcpy(out, pr->text, at);
    _fmemcpy(out + at, inserted, put);
    _fmemcpy(out + at + put, pr->text + end, pr->len - end);
    return (int)total;
}

int prof_write(Profile *pr, const char *dir)
{
    char patch[9];
    int n = prof_format(pr, pr->out, PROF_FILE_MAX + 1);
    int i;

    if (n < 0) return -1;
    for (i = 0; i < pr->nsounds; i++) {
        if (!pr->sound[i].changed) continue;
        _fstrcpy(patch, pr->sound[i].patch);
        if (file_in(dir, patch, ".RBP") < 0) return -1;
        _fmemcpy(&near_voice, &pr->sound[i].voice, sizeof near_voice);
        if (patch_write(file_path, &near_voice) < 0) return -1;
        pr->sound[i].changed = 0;
    }
    if (file_in(dir, pr->name, ".RBG") < 0) return -1;
    if (dos_save_far(file_path, pr->out, (unsigned)n) < 0) return -1;
    _fmemcpy(pr->text, pr->out, (unsigned)n);
    pr->len = (unsigned)n;
    locate_title(pr->text, pr->len, pr);
    return 0;
}
