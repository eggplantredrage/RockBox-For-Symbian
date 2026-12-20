/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2026 Kevin LeBlanc (eggplant48)
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/

/*
 * PCM sink for the S60 port.
 *
 * The C++ shell runs a CMdaAudioOutputStream on its own thread
 * (s60/s60audio.cpp). Each time the stream has copied a buffer it calls
 * s60_audio_fill() for the next one; that is our "DMA complete
 * interrupt". It runs under the emulated interrupt lock, so the Rockbox
 * side locks the sink simply by disabling interrupts, the same way the
 * native targets mask their DMA IRQ.
 */
#include <stdbool.h>
#include <string.h>

#include "config.h"
#include "system.h"
#include "kernel.h"
#include "debug.h"
#include "audiohw.h"
#include "pcm.h"
#include "pcm-internal.h"
#include "pcm_sampr.h"
#include "pcm_sink.h"
#include "s60glue.h"

/* the Rockbox buffer currently being played */
static const unsigned char *pcm_data;
static size_t pcm_size;
static volatile bool s60_pcm_playing;

/* sink lock = interrupts off, nestable */
static int lock_count;
static int lock_oldlevel;

static void sink_lock(void)
{
    int oldlevel = disable_irq_save();
    if (++lock_count == 1)
        lock_oldlevel = oldlevel;
}

static void sink_unlock(void)
{
    if (--lock_count == 0)
        restore_irq(lock_oldlevel);
    else
        restore_irq(HIGHEST_IRQ_LEVEL);
}

/* audio thread */
int s60_audio_fill(void *dst, int size)
{
    unsigned char *out = dst;
    int written = 0;

    sim_enter_irq_handler();

    while (s60_pcm_playing && written < size)
    {
        if (pcm_size == 0)
        {
            const void *addr;
            size_t len;
            if (!pcm_play_dma_complete_callback(PCM_DMAST_OK, &addr, &len))
                break;                  /* Rockbox ran dry or stopped */
            pcm_data = addr;
            pcm_size = len;
            pcm_play_dma_status_callback(PCM_DMAST_STARTED);
        }

        size_t n = MIN(pcm_size, (size_t)(size - written));
        memcpy(out + written, pcm_data, n);
        pcm_data += n;
        pcm_size -= n;
        written  += n;
    }

    sim_exit_irq_handler();

    if (written < size)
        memset(out + written, 0, size - written);

    return written;
}

static void sink_set_freq(uint16_t freq)
{
    /* only 44.1 kHz is offered (HW_SAMPR_CAPS), Rockbox resamples */
    (void)freq;
}

static void sink_dma_start(const void *addr, size_t size)
{
    /* called with the sink locked */
    pcm_data = addr;
    pcm_size = size;
    s60_pcm_playing = true;
    s60_audio_play();
}

static void sink_dma_stop(void)
{
    s60_pcm_playing = false;
    pcm_size = 0;
    s60_audio_stop();
}

static void sink_dma_init(void)
{
    /* the stream itself is opened by s60_audio_init() in system_init() */
}

static void sink_dma_postinit(void)
{
}

struct pcm_sink builtin_pcm_sink = {
    .caps = {
        .samprs       = hw_freq_sampr,
        .num_samprs   = HW_NUM_FREQ,
        .default_freq = HW_FREQ_DEFAULT,
        .volume_type  = PCM_NATIVE_VOLUME_TYPE,
    },
    .ops = {
        .init     = sink_dma_init,
        .postinit = sink_dma_postinit,
        .set_freq = sink_set_freq,
        .lock     = sink_lock,
        .unlock   = sink_unlock,
        .play     = sink_dma_start,
        .stop     = sink_dma_stop,
    },
};

/* ---- audiohw ----------------------------------------------------------- */

void audiohw_set_volume(int volume)
{
    /* volume is in dB, -99 .. 0 (s60_codec.h) */
    s60_audio_set_volume(volume);
#if CONFIG_TUNER
    s60_radio_set_volume(volume);
#endif
}

void audiohw_close(void)
{
#if CONFIG_TUNER
    s60_radio_shutdown();
#endif
    s60_audio_shutdown();
}
