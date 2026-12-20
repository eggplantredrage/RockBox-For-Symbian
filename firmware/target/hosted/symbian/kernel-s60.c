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
 * Interrupt emulation, system tick and user timer for the S60 port.
 *
 * Same model as the 3DS port (game_console/3ds/kernel-3ds.c), on Open C
 * pthreads instead of libctru:
 *
 *  - irq_lock is a recursive mutex. The Rockbox OS thread holds it while
 *    "interrupts are disabled"; the tick thread and the audio thread take
 *    it around every handler (sim_enter_irq_handler/sim_exit_irq_handler).
 *    Rockbox's own kernel threads all live in the one Rockbox OS thread,
 *    so the recursion count follows that OS thread, not Rockbox threads.
 *  - wait_for_interrupt() sleeps until some handler has run, or a tick.
 *
 * Symbian's timer resolution is coarse (User::After rounds up to the
 * nanokernel tick and the scheduler adds jitter), so the tick thread
 * keeps an absolute schedule and catches up instead of drifting.
 */
#include <pthread.h>
#include <unistd.h>
#include <errno.h>
#include <sys/time.h>
#include <time.h>

#include "config.h"
#include "system.h"
#include "kernel.h"
#include "timer.h"
#include "panic.h"
#include "debug.h"
#include "s60glue.h"

/* --- emulated interrupts ------------------------------------------------ */

static pthread_mutex_t irq_lock;
static int irq_level = HIGHEST_IRQ_LEVEL;

static pthread_mutex_t wfi_mtx;   /* set up in s60_kernel_preinit */
static pthread_cond_t  wfi_cond;
static unsigned int    wfi_seq; /* bumped after every handler */

/* Runs on the Rockbox OS thread before main(): Rockbox starts with
 * interrupts disabled, so that thread starts out holding the lock. */
void s60_kernel_preinit(void)
{
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
    pthread_mutex_init(&irq_lock, &attr);
    pthread_mutexattr_destroy(&attr);

    pthread_mutex_init(&wfi_mtx, NULL);
    pthread_cond_init(&wfi_cond, NULL);

    pthread_mutex_lock(&irq_lock);
    irq_level = HIGHEST_IRQ_LEVEL;
}

int set_irq_level(int level)
{
    /* Serializes with handlers: also waits for a running handler */
    pthread_mutex_lock(&irq_lock);

    int oldlevel = irq_level;
    irq_level = level;

    if (oldlevel == 0 && level != 0)
        return oldlevel;                  /* disabling: keep holding it */

    if (oldlevel != 0 && level == 0)
        pthread_mutex_unlock(&irq_lock);  /* enabling: drop the hold */

    pthread_mutex_unlock(&irq_lock);
    return oldlevel;
}

void sim_enter_irq_handler(void)
{
    pthread_mutex_lock(&irq_lock);
}

void sim_exit_irq_handler(void)
{
    pthread_mutex_unlock(&irq_lock);

    pthread_mutex_lock(&wfi_mtx);
    wfi_seq++;
    pthread_cond_signal(&wfi_cond);
    pthread_mutex_unlock(&wfi_mtx);
}

static void abs_timeout_us(struct timespec *ts, long us)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    long long nsec = (long long)tv.tv_usec * 1000 + (long long)us * 1000;
    ts->tv_sec  = tv.tv_sec + (time_t)(nsec / 1000000000LL);
    ts->tv_nsec = (long)(nsec % 1000000000LL);
}

/* core_sleep(): idle until a handler ran (or one tick passed) */
void wait_for_interrupt(void)
{
    struct timespec ts;
    abs_timeout_us(&ts, 1000000 / HZ);

    pthread_mutex_lock(&wfi_mtx);
    unsigned int seq = wfi_seq;
    while (seq == wfi_seq)
    {
        if (pthread_cond_timedwait(&wfi_cond, &wfi_mtx, &ts) == ETIMEDOUT)
            break;
    }
    pthread_mutex_unlock(&wfi_mtx);
}

/* --- time source -------------------------------------------------------- */

static unsigned long long now_us(void)
{
    /* gettimeofday() follows the phone clock, which the network can set.
     * Good enough for a tick; a jump only shifts the schedule below. */
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (unsigned long long)tv.tv_sec * 1000000ULL + tv.tv_usec;
}

/* --- tick and user timer ------------------------------------------------ */

static pthread_t irq_thread;
static volatile int irq_thread_running;
static volatile int irq_thread_quit;

static unsigned long tick_period_us;

static int timer_prio = -1;
static void (*volatile user_timer_callback)(void);
static void (*unregister_cb)(void);
static volatile unsigned long user_period_us;   /* 0 = off */
static volatile int user_timer_changed;

static void *irq_thread_run(void *arg)
{
    (void)arg;
    s60_trap_exceptions();
    s60_logf("rockbox: tick thread running\n");
    unsigned long long next_tick = now_us() + tick_period_us;
    unsigned long long next_user = 0;

    while (!irq_thread_quit)
    {
        unsigned long long now = now_us();

        if (user_timer_changed)
        {
            user_timer_changed = 0;
            next_user = user_period_us ? now + user_period_us : 0;
        }

        /* sleep until the nearest deadline */
        unsigned long long deadline = next_tick;
        if (next_user && next_user < deadline)
            deadline = next_user;
        if (deadline > now)
            usleep((useconds_t)(deadline - now));

        now = now_us();

        /* clock jumped or we were frozen in the background: resync */
        if (now > next_tick + 1000000ULL || now + 1000000ULL < next_tick)
            next_tick = now;

        while (now >= next_tick)
        {
            sim_enter_irq_handler();
            call_tick_tasks();
            sim_exit_irq_handler();
            next_tick += tick_period_us;
        }

        if (next_user && now >= next_user)
        {
            sim_enter_irq_handler();
            void (*callback)(void) = user_timer_callback;
            if (callback)
                callback();
            sim_exit_irq_handler();

            next_user += user_period_us;
            if (next_user <= now)          /* don't pile up callbacks */
                next_user = now + user_period_us;
        }
    }

    return NULL;
}

void tick_start(unsigned int interval_in_ms)
{
    s60_logf("rockbox: tick_start %u ms\n", interval_in_ms);
    tick_period_us = interval_in_ms * 1000UL;

    if (irq_thread_running)
        return;

    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 32 * 1024);

    irq_thread_quit = 0;
    if (pthread_create(&irq_thread, &attr, irq_thread_run, NULL) != 0)
        panicf("tick_start: cannot create irq thread");
    pthread_attr_destroy(&attr);

    /* TODO: raise its priority. Open C has no sched_setparam; the C++
     * shell can do RThread::SetPriority(EPriorityMore) on it if needed. */
    irq_thread_running = 1;
}

void s60_kernel_shutdown(void)
{
    if (!irq_thread_running)
        return;

    /* the irq thread may be waiting to enter a handler */
    enable_irq();

    irq_thread_quit = 1;
    pthread_join(irq_thread, NULL);
    irq_thread_running = 0;
}

/* timer.h: TIMER_FREQ cycles per second */
static void user_timer_set(long cycles)
{
    user_period_us = (unsigned long)((long long)cycles * 1000000LL / TIMER_FREQ);
    if (user_period_us == 0)
        user_period_us = 1;
    user_timer_changed = 1;
}

bool timer_register(int reg_prio, void (*unregister_callback)(void),
                    long cycles, void (*timer_callback)(void))
{
    if (reg_prio <= timer_prio || cycles <= 0)
        return false;

    /* like the native targets: tell the owner it lost the timer */
    if (unregister_cb != NULL) {
        void (*cb)(void) = unregister_cb;
        unregister_cb = NULL;
        cb();
    }

    int oldlevel = disable_irq_save();
    timer_prio = reg_prio;
    user_timer_callback = timer_callback;
    unregister_cb = unregister_callback;
    restore_irq(oldlevel);

    user_timer_set(cycles);
    return true;
}

bool timer_set_period(long cycles)
{
    if (cycles <= 0)
        return false;

    user_timer_set(cycles);
    return true;
}

void timer_unregister(void)
{
    user_period_us = 0;
    user_timer_changed = 1;

    /* a handler holds the irq lock while calling the callback */
    int oldlevel = disable_irq_save();
    user_timer_callback = NULL;
    unregister_cb = NULL;
    timer_prio = -1;
    restore_irq(oldlevel);
}
