/* SPDX-License-Identifier: MIT */
#include "opl.h"
#include "preview.h"

#define TICKS_PER_DAY 0x1800B0UL
#define PREVIEW_TICKS 18UL   /* about a second at 18.2 Hz */
#define MIDDLE_C 48

static int playing;
static unsigned long start_tick;

void preview_start(const Patch *p, unsigned count, unsigned long now)
{
    preview_stop();
    if (opl_chip() == 0) return;
    if (opl_chip() == 3 && p->has4) opl_set_voice(&p->v4, 4, p->octave);
    else opl_set_voice(&p->v2, 2, p->octave);
    if ((count == 0 ? opl_note_on(MIDDLE_C) : opl_count_on(count)) < 0) return;
    start_tick = now;
    playing = 1;
}

void preview_poll(unsigned long now)
{
    unsigned long elapsed;

    if (!playing) return;
    elapsed = now >= start_tick ? now - start_tick : now + TICKS_PER_DAY - start_tick;
    if (elapsed >= PREVIEW_TICKS) preview_stop();
}

void preview_stop(void)
{
    if (!playing) return;
    playing = 0;
    opl_all_off();
}
