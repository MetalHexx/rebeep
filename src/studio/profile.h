/* ReBeep Studio: a game profile and the patches it plays. The .RBG text is read as ReBeep reads it (startup/profile.asm:
   its lines, sections and patch names), plus the studio's own [SOUND] sections, which ReBeep ignores: what to show and
   play for each patch. The studio writes back only the profile's Title and the patches it changed; every other byte of
   the file stays as it was read. Everything big is far: a Profile is a static, never a local.
   SPDX-License-Identifier: MIT */
#ifndef RBSTUDIO_PROFILE_H
#define RBSTUDIO_PROFILE_H

#include "patch.h"

#define PROF_SOUNDS 8        /* ReBeep's limit on a profile's patches */
#define PROF_FILE_MAX 4096   /* ReBeep's limit on a .RBG, in bytes */
#define PROF_TITLE_LEN 24
#define SOUND_NAME_LEN 14   /* the patch editor's top row fits 14 */
#define SOUND_DESC_LEN 53   /* the Profile screen's column fits 54 */
#define PROFILES_FACTORY_DIR "FACTORY\\PROFILES"   /* under the program folder */

typedef struct {
    char patch[9];                  /* the patch's file name, upper case: "ENGINE" */
    char name[SOUND_NAME_LEN + 1];  /* NAME=, or the file name when it has no [SOUND] */
    char desc[SOUND_DESC_LEN + 1];  /* DESCRIPTION=, or "" */
    unsigned pitch;                 /* PITCH=, a timer count; 0: none, plays at middle C */
    unsigned char described;        /* a [SOUND] described it */
    unsigned char changed;          /* the voice differs from its file: the * mark. The caller sets it; prof_write clears it */
    Patch voice;                    /* the voice as it stands; voice.name is the patch's file name */
} Sound;

typedef struct {
    char folder[9], name[9];         /* where it was read from: "FACTORY" "GPC", "USER" "GPC2" */
    char title[PROF_TITLE_LEN + 1];  /* [PROFILE] NAME=, or "" when the file has none */
    char origin[9];                  /* [PROFILE] ORIGIN=: the factory profile this one started from, upper case; "" for none */
    int nsounds;                     /* in screen order: the [SOUND]s in file order, then the rest */
    Sound __far *sound;              /* PROF_SOUNDS of them, _fmalloc'ed by prof_init: the voices are far */
    char __far *text;                /* the file as read, for the writer (PROF_FILE_MAX + 1) */
    unsigned len;                    /* its length */
    char __far *out;                 /* the writer's buffer (PROF_FILE_MAX + 1) */
    unsigned head_end;               /* in text: just after the [PROFILE] header's line; 0 with no such header */
    unsigned name_at, name_end;      /* in text: the value of [PROFILE]'s NAME=; equal when there is no such line */
} Profile;

/* Allocates sound[], text and out once (a Profile is zeroed, like any static, before its first call; a second call
   keeps what it has). Returns 0, or -1 when memory runs out. */
int prof_init(Profile *pr);

/* Parses a profile file's text into `pr` (not pr->text, which prof_load fills): the Title, and the sounds in screen order
   with their names, descriptions and pitches; the voices are left empty. Refusals return -1 with a short reason in
   `err`, such as "line 12: [SOUND] NAME is not 1 to 14 characters" or "[SOUND] ENGINX: not a patch this profile plays",
   and `pr` is then unusable. The patches the profile plays are [PROFILE] DEFAULT= and every [RULE] and [EFFECT] PATCH=,
   upper case and without repeats, first seen first; more than PROF_SOUNDS, or a file over PROF_FILE_MAX, is refused.
   [SOUND] sections: PATCH= (required, a patch the profile plays, once), NAME= (1 to 14 characters; absent: the file
   name), DESCRIPTION= (at most 53), PITCH= (a count as ReBeep's profile reader takes one: decimal, or hex with a
   trailing H, 1 to 65535; absent: 0). Each patch has at most one [SOUND].
   [PROFILE] ORIGIN= (a name, in any case) is read into `origin`, cleared on every parse: the first value that passes
   name_valid wins, any other is ignored, and none is ever a reason to refuse the profile. */
int prof_parse(const char __far *text, unsigned len, Profile *pr, char *err, unsigned errlen);

/* Reads <dir>\<name>.RBG into `pr` and parses it, then each sound's <dir>\<PATCH>.RBP into its voice. `dir` is the
   profile's own folder, without a trailing backslash; `folder` and `name` are where it came from ("USER", "GPC2"),
   both valid names. A refusal returns -1 with the reason ("GPC.RBG line 12: ...", "ENGINE.RBP line 7: ..."); `pr` is
   then unusable. */
int prof_load(Profile *pr, const char *dir, const char *folder, const char *name, char *err, unsigned errlen);

/* The file `pr->text` with `pr->title` as [PROFILE]'s NAME= value, into `out` (pr->out): every other byte as read,
   the line's key spelling, spacing and line end too. With no NAME= line, one is written right after the [PROFILE]
   header, CRLF; an empty title writes none. Returns the bytes, or -1 when the result is over PROF_FILE_MAX or the title
   is not 1 to 24 characters without a control character (an empty one stays valid only for a file with no NAME=). */
int prof_format(const Profile *pr, char __far *out, unsigned outmax);

/* Saves each sound with `changed` to <dir>\<PATCH>.RBP (clearing the mark), then the profile to <dir>\<pr->name>.RBG
   through dos_save_far. `dir` exists. To save a profile under a new name, set pr->folder and pr->name first: the .RBG
   is written as the new name's. On success `pr->text` is the text written. Returns 0, or -1 at the first failure, with
   dos_write_why set when the disk was the cause. */
int prof_write(Profile *pr, const char *dir);

/* Releases the buffers and clears `pr`. */
void prof_free(Profile *pr);

#endif
