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
 * The one interface between the Rockbox core (plain C, built by Rockbox's
 * own make with a modern arm-none-eabi-gcc) and the Symbian application
 * shell (C++, built by abld/GCCE from packaging/symbian).
 *
 * Keep this header free of Rockbox and Symbian includes: both sides
 * include it.
 *
 * Threads in the process:
 *   UI thread     - Symbian AppUi, active scheduler, window, keys, RemCon
 *   rockbox       - one pthread that runs main(); all Rockbox kernel
 *                   threads are switched inside it by the ARM asm scheduler
 *   rb-irq        - pthread that plays the timer interrupt (kernel-s60.c)
 *   rb-audio      - RThread with its own active scheduler owning the
 *                   CMdaAudioOutputStream; plays the PCM DMA interrupt
 */
#ifndef __S60GLUE_H__
#define __S60GLUE_H__

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------
 * Implemented by the C++ shell, called from the Rockbox side
 * ------------------------------------------------------------------- */

/* Copy a rectangle of the RGB565 framebuffer (fb_width pixels per row)
 * to the screen. Safe to call from any thread; never blocks for long. */
void s60_lcd_present(const unsigned short *fb, int fb_width,
                     int x, int y, int w, int h);

/* The audio stream. All calls are asynchronous and safe from any
 * thread; the audio thread pulls data with s60_audio_fill(). */
void s60_audio_init(void);
void s60_audio_play(void);
void s60_audio_stop(void);
void s60_audio_set_volume(int db);    /* -99 .. 0 dB */
void s60_audio_shutdown(void);

/* FM radio (s60radio.cpp). Frequencies in Hz. The tuner works
 * asynchronously: s60_radio_tune() returns at once, and
 * s60_radio_tune_done() tells when the tune numbered
 * s60_radio_tune_seq() has finished. */
enum s60_radio_state
{
    S60_RADIO_OFF = 0,
    S60_RADIO_STARTING,
    S60_RADIO_READY,
    S60_RADIO_NO_ANTENNA,
    S60_RADIO_ERROR,
};
int  s60_radio_init(void);            /* 1 if the phone has a usable radio */
void s60_radio_power(int on);
void s60_radio_tune(int hz);
int  s60_radio_tune_seq(void);
int  s60_radio_tune_done(int seq, int *ok);
void s60_radio_mute(int mute);
void s60_radio_mono(int mono);
void s60_radio_japan(int japan);
void s60_radio_set_volume(int db);    /* -99 .. 0 dB */
int  s60_radio_state(void);
int  s60_radio_signal(int *max);
int  s60_radio_stereo(void);
void s60_radio_shutdown(void);

/* Keep the backlight on (1) or let Symbian time it out (0) */
void s60_backlight_set(int on);

/* Battery charge in percent, or -1 if unknown */
int  s60_battery_percent(void);
/* 1 if a charger is connected */
int  s60_charger_connected(void);

/* Executable memory for codecs and plugins (RChunk::CreateLocalCode).
 * s60_code_sync() must be called after writing code (IMB). */
void *s60_code_alloc(unsigned long size);
void  s60_code_free(void *addr);
void  s60_code_sync(void *addr, unsigned long size);

/* Rockbox has returned from main() / powered off: close the app */
void s60_rockbox_exited(void);

/* Debug output to RDebug, also appended to E:\rockbox-s60-log.txt */
void s60_debug_print(const char *msg);
/* printf-style boot log line (system-s60.c) */
void s60_logf(const char *fmt, ...);
/* Log CPU exceptions of the calling thread to the boot log */
void s60_trap_exceptions(void);

/* ---------------------------------------------------------------------
 * Implemented by the Rockbox side, called from the C++ shell
 * ------------------------------------------------------------------- */

/* Start the Rockbox thread. Returns 0 on success. */
int  s60_rockbox_start(void);

/* Ask Rockbox to shut down cleanly (sends SYS_POWEROFF).
 * s60_rockbox_exited() is called once it is done. */
void s60_rockbox_request_exit(void);

/* Phone keys, already translated from TStdScanCode by the C++ shell
 * (s60/s60app.cpp, which has the real e32keys.h names). */
enum s60_key {
    S60_KEY_NONE = 0,
    S60_KEY_UP,
    S60_KEY_DOWN,
    S60_KEY_LEFT,
    S60_KEY_RIGHT,
    S60_KEY_SELECT,      /* d-pad centre, Enter */
    S60_KEY_LSK,         /* left softkey */
    S60_KEY_RSK,         /* right softkey */
    S60_KEY_CALL,        /* green key */
    S60_KEY_CLEAR,       /* C / backspace */
    S60_KEY_SPACE,
    S60_KEY_PREV,        /* ',' on the QWERTY */
    S60_KEY_NEXT,        /* '.' on the QWERTY */
};
void s60_key_event(int key, int down);

/* Media/volume keys from RemCon (side keys, headset remote). */
enum s60_media_key {
    S60_MEDIA_VOL_UP = 1,
    S60_MEDIA_VOL_DOWN,
    S60_MEDIA_PLAY_PAUSE,
    S60_MEDIA_NEXT,
    S60_MEDIA_PREV,
    S60_MEDIA_STOP,
};
void s60_media_key(int key, int down);

/* The app went to the background (0) or came back (1) */
void s60_focus_changed(int foreground);

/* Called on the audio thread: fill dst with up to size bytes of
 * 44.1 kHz 16-bit stereo PCM. Returns the number of bytes of real audio
 * written (the rest is silence); 0 means Rockbox has nothing to play. */
int  s60_audio_fill(void *dst, int size);

#ifdef __cplusplus
}
#endif

#endif /* __S60GLUE_H__ */
