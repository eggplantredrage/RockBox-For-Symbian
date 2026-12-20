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
 * LCD driver for the S60 port.
 *
 * Rockbox draws into its normal RGB565 framebuffer. lcd_update*() hands
 * the dirty rectangle to the C++ shell, which copies it into a shadow
 * buffer and asks the UI thread to blit it to the window. While the app
 * is in the background nothing is copied at all.
 */
#include <string.h>

#include "config.h"
#include "system.h"
#include "kernel.h"
#include "lcd.h"
#include "button.h"
#include "s60glue.h"

extern volatile int s60_rockbox_ready; /* button-s60.c */

static volatile bool display_on = true;

static bool first_update = true;

void lcd_init_device(void)
{
    s60_logf("rockbox: lcd_init_device\n");
}

void lcd_update(void)
{
    if (first_update)
    {
        first_update = false;
        s60_logf("rockbox: first lcd_update\n");
    }
    if (display_on)
        s60_lcd_present(FBADDR(0, 0), LCD_WIDTH, 0, 0, LCD_WIDTH, LCD_HEIGHT);
}

void lcd_update_rect(int x, int y, int width, int height)
{
    if (!display_on)
        return;

    if (x + width > LCD_WIDTH)
        width = LCD_WIDTH - x;   /* Clip right */
    if (x < 0)
        width += x, x = 0;       /* Clip left */
    if (width <= 0)
        return;

    if (y + height > LCD_HEIGHT)
        height = LCD_HEIGHT - y; /* Clip bottom */
    if (y < 0)
        height += y, y = 0;      /* Clip top */
    if (height <= 0)
        return;

    s60_lcd_present(FBADDR(0, 0), LCD_WIDTH, x, y, width, height);
}

bool lcd_active(void)
{
    return display_on;
}

/* Called from the UI thread when the app goes to/from the background */
void s60_focus_changed(int foreground)
{
    display_on = foreground != 0;

    if (foreground && s60_rockbox_ready)
    {
        /* the window was covered: have Rockbox redraw everything */
        sim_enter_irq_handler();
        button_queue_post(BUTTON_REDRAW, 0);
        sim_exit_irq_handler();
    }
}
