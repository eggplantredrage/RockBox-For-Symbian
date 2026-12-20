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

/* FM radio of Symbian S60 phones (firmware/target/hosted/symbian) */
#ifndef _S60_TUNER_H_
#define _S60_TUNER_H_

#define HAVE_RADIO_REGION

void s60_tuner_init(void);
int s60_tuner_set(int setting, int value);
int s60_tuner_get(int setting);

#ifndef CONFIG_TUNER_MULTI
#define tuner_set s60_tuner_set
#define tuner_get s60_tuner_get
#endif

#endif /* _S60_TUNER_H_ */
