/*
 * Rockbox for Symbian S60 - application shell
 * Copyright (C) 2026 Kevin LeBlanc (eggplant48)
 * GPL v2 or later, see the Rockbox COPYING file.
 *
 * Per-phone settings for the C++ shell. Must match the Rockbox config
 * header the core was built with (firmware/export/config/nokia6790.h).
 */
#ifndef S60CONFIG_H
#define S60CONFIG_H

/* Nokia 6790 Surge: 320x240 landscape */
#define S60_LCD_WIDTH   320
#define S60_LCD_HEIGHT  240

/* the application UID (UID3). 0xE... is the test range: fine for
 * self-signed builds you install yourself. Keep it in step with
 * rockbox.mmp, rockbox_reg.rss and rockbox.pkg. */
#define S60_APP_UID     0xE0F60790

/* PCM stream buffers: 3 x 4096 frames of 16-bit stereo, ~280 ms */
#define S60_AUDIO_BUFFERS       3
#define S60_AUDIO_BUFFER_BYTES  (4096 * 4)

#endif
