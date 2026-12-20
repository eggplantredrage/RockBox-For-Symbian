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
 * Start-up, shutdown and power for Rockbox as an S60 application.
 *
 * The C++ shell (s60/s60app.cpp) owns E32Main and the UI thread. Once
 * the window is up it calls s60_rockbox_start(), which creates one
 * pthread that runs Rockbox's main(). power_off() longjmp()s back out
 * of main() so the thread can end and the app can close.
 */
#include <pthread.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
#include <stdarg.h>

#include "config.h"
#include "system.h"
#include "kernel.h"
#include "power.h"
#include "powermgmt.h"
#include "button.h"
#include "debug.h"
#include "s60glue.h"

/* apps/main.c. Nothing on the Symbian side calls main(): E32Main is in
 * the C++ shell, and Open C's libcrt0 (which would call main) is not
 * linked. */
extern int main(void);

void s60_logf(const char *fmt, ...)
{
    char buf[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    s60_debug_print(buf);
}

uintptr_t *stackbegin;
uintptr_t *stackend;

/* Room for main() and everything Open C does underneath; Rockbox's other
 * threads get their own stacks from the Rockbox kernel. Symbian on the
 * phone caps a thread's stack at 80 kB (pthread_create then fails with
 * EAGAIN), so ask for that and step down if it's refused. */
static const size_t rockbox_os_thread_stacks[] = {
    80 * 1024, 64 * 1024, 32 * 1024,
};

extern volatile int s60_rockbox_ready; /* button-s60.c */

static pthread_t rockbox_thread;
static jmp_buf poweroff_buf;
static volatile int rockbox_running;

static void *rockbox_thread_run(void *arg)
{
    (void)arg;

    /* hosted: the OS owns this stack, thread.c only needs a marker */
    volatile uintptr_t stack = 0;
    stackbegin = stackend = (uintptr_t *)&stack;

    s60_trap_exceptions();
    s60_logf("rockbox: thread started, stack near %p\n", (void *)&stack);

    s60_kernel_preinit();
    s60_logf("rockbox: kernel preinit done, calling main()\n");

    if (setjmp(poweroff_buf) == 0)
    {
        rockbox_running = 1;
        main();
        s60_logf("rockbox: main() returned\n");
    }
    else
        s60_logf("rockbox: powered off\n");

    /* back from power_off() (or main() returned) */
    s60_rockbox_ready = 0;
    rockbox_running = 0;
    s60_kernel_shutdown();
    s60_rockbox_exited();
    return NULL;
}

int s60_rockbox_start(void)
{
    int rc = -1;

    for (size_t i = 0; i < ARRAYLEN(rockbox_os_thread_stacks); i++)
    {
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, rockbox_os_thread_stacks[i]);
        rc = pthread_create(&rockbox_thread, &attr, rockbox_thread_run, NULL);
        pthread_attr_destroy(&attr);

        s60_logf("rockbox: pthread_create, %u kB stack -> %d\n",
                 (unsigned)(rockbox_os_thread_stacks[i] / 1024), rc);
        if (rc == 0)
            break;
    }
    return rc;
}

void s60_rockbox_request_exit(void)
{
    if (!rockbox_running)
    {
        s60_rockbox_exited();
        return;
    }
    if (!s60_rockbox_ready)
        return;     /* still starting; TODO: remember and post later */

    /* the UI thread acts as an interrupt here */
    sim_enter_irq_handler();
    queue_broadcast(SYS_POWEROFF, 0);
    sim_exit_irq_handler();
}

void power_off(void)
{
    s60_logf("rockbox: power_off\n");
    /* only ever called on the Rockbox OS thread. Let the audio thread
     * finish a handler it may be waiting to enter before we wait for it
     * to exit. */
    enable_irq();
    s60_audio_shutdown();
    longjmp(poweroff_buf, 1);
}

void system_init(void)
{
    s60_logf("rockbox: system_init\n");
    s60_audio_init();
    s60_logf("rockbox: audio init done\n");
}

void system_reboot(void)
{
    /* there is nothing to reboot into: just quit */
    power_off();
}

void system_exception_wait(void)
{
    /* after a panic: wait for a key, then quit */
    while (button_read_device() == BUTTON_NONE)
        usleep(50000);
    while (button_read_device() != BUTTON_NONE)
        usleep(50000);
}

int hostfs_init(void)
{
    s60_logf("rockbox: hostfs_init\n");
    return 0;
}

#ifdef HAVE_STORAGE_FLUSH
int hostfs_flush(void)
{
    /* Open C writes through the file server; nothing to sync */
    return 0;
}
#endif

/* ---- power ------------------------------------------------------------ */

int _battery_level(void)
{
    int level = s60_battery_percent();
    return level < 0 ? 100 : level;
}

#if CONFIG_CHARGING
unsigned int power_input_status(void)
{
    return s60_charger_connected() ? POWER_INPUT_MAIN_CHARGER
                                   : POWER_INPUT_NONE;
}

bool charging_state(void)
{
    return s60_charger_connected() != 0;
}
#endif
