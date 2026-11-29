/* ReBeep Studio: a copy's factory original. A profile's file may say ORIGIN=NAME, the factory profile it started from;
   the list that chooses a sound's patch then offers that profile's own sounds as one more bank, first in the list, so a
   sound can be put back as it shipped. The bank is a Library's origin bank (library.h): this module reads the factory
   profile and puts it there.
   SPDX-License-Identifier: MIT */
#ifndef RBSTUDIO_ORIGIN_H
#define RBSTUDIO_ORIGIN_H

#include "library.h"
#include "proflib.h"

/* Reads the factory profile FACTORY\<origin> (every .RBG and .RBP of it, as prof_load does, from the folder plib_dir names
   under `pl`) and puts its sounds first in `lib` as the origin bank, headed "<origin> (FACTORY)": one row for each sound
   in the profile's screen order, with its patch file, 4-op mark and octave from the .RBP and its NAME=. `origin` is
   untrusted text (a profile's ORIGIN=): it goes through plib_dir. Returns 0 when the bank is there. Returns -1, with
   `lib` as it was, for no origin ("" is none), a name plib_dir refuses, a profile that is missing or does not read whole
   (the reason is logged), no sounds, no room in the list or no memory; the list then goes on without the bank. The
   caller ends it with lib_origin_drop. */
int origin_add(Library *lib, const ProfLib *pl, const char *origin);

#endif
