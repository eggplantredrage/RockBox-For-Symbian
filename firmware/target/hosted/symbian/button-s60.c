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
 * Button driver for the S60 port.
 *
 * The UI thread translates key down/up events (TStdScanCode) into
 * enum s60_key and calls s60_key_event(); we keep the set of
 * held buttons in a word that button_read_device() returns when the
 * Rockbox button tick polls it.
 */
#include <stdbool.h>

#include "config.h"
#include "system.h"
#include "kernel.h"
#include "button.h"
#include "powermgmt.h"
#include "s60glue.h"

static volatile int held_buttons;

/* set once the button queue exists; until then the UI thread must not
 * post events (Android does the same in button_init_device) */
volatile int s60_rockbox_ready;

static int key_to_button(int key)
{
    switch (key)
    {
    case S60_KEY_UP:     return BUTTON_UP;
    case S60_KEY_DOWN:   return BUTTON_DOWN;
    case S60_KEY_LEFT:   return BUTTON_LEFT;
    case S60_KEY_RIGHT:  return BUTTON_RIGHT;
    case S60_KEY_SELECT: return BUTTON_SELECT;
    case S60_KEY_LSK:    return BUTTON_MENU;
    case S60_KEY_RSK:    return BUTTON_BACK;
    case S60_KEY_CALL:   return BUTTON_USER;
    case S60_KEY_CLEAR:  return BUTTON_POWER;
    case S60_KEY_SPACE:  return BUTTON_PLAY;
    case S60_KEY_PREV:   return BUTTON_PREV;
    case S60_KEY_NEXT:   return BUTTON_NEXT;
    default:             return BUTTON_NONE;
    }
}

void s60_key_event(int key, int down)
{
    int button = key_to_button(key);
    if (button == BUTTON_NONE)
        return;

    /* single writer (the UI thread), so no lock is needed */
    if (down)
        held_buttons |= button;
    else
        held_buttons &= ~button;
}

void s60_media_key(int key, int down)
{
    long button;

    /* RemCon reports press/release; Rockbox wants one event per press
     * (and repeats for held volume keys, which RemCon sends itself) */
    if (!down)
        return;

    switch (key)
    {
    case S60_MEDIA_VOL_UP:     button = BUTTON_MULTIMEDIA_VOLUME_UP;   break;
    case S60_MEDIA_VOL_DOWN:   button = BUTTON_MULTIMEDIA_VOLUME_DOWN; break;
    case S60_MEDIA_PLAY_PAUSE: button = BUTTON_MULTIMEDIA_PLAYPAUSE;   break;
    case S60_MEDIA_NEXT:       button = BUTTON_MULTIMEDIA_NEXT;        break;
    case S60_MEDIA_PREV:       button = BUTTON_MULTIMEDIA_PREV;        break;
    case S60_MEDIA_STOP:       button = BUTTON_MULTIMEDIA_STOP;        break;
    default:                   return;
    }

    if (!s60_rockbox_ready)
        return;

    sim_enter_irq_handler();
    reset_poweroff_timer();
    button_queue_post(button, 0);
    sim_exit_irq_handler();
}

void button_init_device(void)
{
    held_buttons = 0;
    /* the kernel and the button queue are up from here on */
    s60_rockbox_ready = 1;
    s60_logf("rockbox: button_init_device, Rockbox ready\n");
}

int button_read_device(void)
{
    return held_buttons;
}
