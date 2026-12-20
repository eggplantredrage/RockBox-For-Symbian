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

#ifndef _BUTTON_TARGET_H_
#define _BUTTON_TARGET_H_

/*
 * Logical buttons of an S60 3rd Edition keypad phone.
 * Nokia 6790 Surge mapping (see button-s60.c for the scancodes):
 *
 *   D-pad            UP / DOWN / LEFT / RIGHT
 *   D-pad centre     SELECT
 *   Left softkey     MENU
 *   Right softkey    BACK
 *   Green call key   USER   (hotkey, long press: WPS)
 *   C / backspace    POWER  (long press: stop, quit)
 *   Space            PLAY   (play/pause in the WPS)
 *   , and .          PREV / NEXT
 *
 * Side volume keys and headset buttons come in through RemCon as
 * BUTTON_MULTIMEDIA_* events, not as bits here.
 */
#define BUTTON_UP           0x00000001
#define BUTTON_DOWN         0x00000002
#define BUTTON_LEFT         0x00000004
#define BUTTON_RIGHT        0x00000008
#define BUTTON_USER         0x00000010
#define BUTTON_MENU         0x00000020
#define BUTTON_BACK         0x00000040
#define BUTTON_POWER        0x00000080
#define BUTTON_SELECT       0x00000100
#define BUTTON_PREV         0x00000200
#define BUTTON_NEXT         0x00000400
#define BUTTON_PLAY         0x00000800

#define BUTTON_MAIN         0x0FFF

/* Software power-off: hold C for about 3 seconds */
#define POWEROFF_BUTTON BUTTON_POWER
#define POWEROFF_COUNT 30

#endif /* _BUTTON_TARGET_H_ */
