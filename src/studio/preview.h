/* ReBeep Studio: the patch preview. A patch played for about a second, at middle C or at a timer count, for the patch
   list and the profile screens.
   SPDX-License-Identifier: MIT */
#ifndef RBSTUDIO_PREVIEW_H
#define RBSTUDIO_PREVIEW_H

#include "patch.h"

/* Plays `p` for about a second: its 4-OP variant on an OPL3 when it has one, else its 2-OP voice, at its own octave;
   at timer count `count`, or middle C (note 48, the editor's C4) when count is 0. A preview already playing is
   keyed off first. `now` is the BIOS tick count. */
void preview_start(const Patch *p, unsigned count, unsigned long now);

/* Keys the preview off once about 18 ticks have passed since it started. Call every pass of a screen's loop. */
void preview_poll(unsigned long now);

/* Keys it off at once: on any move, Enter, Esc, and before another screen programs the chip. */
void preview_stop(void);

#endif
