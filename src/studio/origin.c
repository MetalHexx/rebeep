/* SPDX-License-Identifier: MIT */
#include <stdio.h>
#include <string.h>

#include "log.h"
#include "origin.h"

#define FACTORY_FOLDER "FACTORY"

typedef char origin_max_is_profile_max[LIB_ORIGIN_MAX == PROF_SOUNDS ? 1 : -1];
typedef char origin_name_is_sound_name[LIB_ORIGIN_NAME == SOUND_NAME_LEN ? 1 : -1];

/* Static: a Profile is never a local, and the stack is 2 KB. */
static Profile profile;
static OriginRow rows[LIB_ORIGIN_MAX];
static char dir[LIB_DIR_LEN];
static char err[80];

int origin_add(Library *lib, const ProfLib *pl, const char *origin)
{
    char label[LIB_LABEL_LEN];
    int rc = -1;
    int i;

    if (origin[0] == '\0') return -1;
    if (plib_dir(pl, FACTORY_FOLDER, origin, dir, sizeof dir) < 0) {
        log_line("Origin %.8s skipped: not a usable profile name", origin);
        return -1;
    }
    if (prof_init(&profile) < 0) {
        log_line("Origin %s skipped: out of memory", origin);
        return -1;
    }
    if (prof_load(&profile, dir, FACTORY_FOLDER, origin, err, sizeof err) < 0) {
        log_line("Origin FACTORY\\%s skipped: %s", origin, err);
    } else if (profile.nsounds < 1) {
        log_line("Origin FACTORY\\%s skipped: it has no sounds", origin);
    } else {
        for (i = 0; i < profile.nsounds; i++) {
            const Sound __far *sd = &profile.sound[i];

            memset(&rows[i], 0, sizeof rows[i]);
            _fstrcpy(rows[i].patch, sd->patch);
            _fstrcpy(rows[i].name, sd->name);
            rows[i].has4 = sd->voice.has4;
            rows[i].octave = sd->voice.octave;
        }
        sprintf(label, "%s (FACTORY)", origin);
        if (lib_origin_add(lib, dir, label, rows, profile.nsounds) == 0) rc = 0;
        else log_line("Origin FACTORY\\%s skipped: no room in the patch list", origin);
    }
    prof_free(&profile);
    return rc;
}
