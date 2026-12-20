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
 * DEBUGF/LDEBUGF output for the S60 port: stderr goes nowhere on the
 * phone, so send it to RDebug (visible with TRK/Carbide or a debug
 * monitor app). Also appended to E:/.rockbox/s60debug.txt when
 * S60_DEBUG_TO_FILE is defined.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "debug.h"
#include "s60glue.h"

#ifdef S60_DEBUG_TO_FILE
static FILE *debug_file;
#endif

static void debug_out(const char *buf)
{
    s60_debug_print(buf);
#ifdef S60_DEBUG_TO_FILE
    if (!debug_file)
        debug_file = fopen("E:/.rockbox/s60debug.txt", "a");
    if (debug_file)
    {
        fputs(buf, debug_file);
        fflush(debug_file);
    }
#endif
}

void debug_init(void)
{
}

void debugf(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    debug_out(buf);
}

void ldebugf(const char *file, int line, const char *fmt, ...)
{
    char buf[256];
    int n = snprintf(buf, sizeof(buf), "%s:%d ", file, line);
    if (n < 0 || n >= (int)sizeof(buf))
        n = 0;

    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf + n, sizeof(buf) - n, fmt, ap);
    va_end(ap);
    debug_out(buf);
}
