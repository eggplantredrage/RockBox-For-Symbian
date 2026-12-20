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

#ifndef _BACKLIGHT_TARGET_H_
#define _BACKLIGHT_TARGET_H_

#include <stdbool.h>

/* See backlight.c. Symbian owns the real backlight timer: "on" means
 * we keep resetting the inactivity timer, "off" means we let the phone
 * time out on its own. */
bool backlight_hw_init(void);
void backlight_hw_on(void);
void backlight_hw_off(void);

#endif /* _BACKLIGHT_TARGET_H_ */
