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

#ifndef __SYSTEM_TARGET_H__
#define __SYSTEM_TARGET_H__

#include <stdbool.h>
#include "config.h"
#include "gcc_extensions.h"

/*
 * Interrupt emulation (kernel-s60.c)
 *
 * Rockbox's own ARM scheduler switches all Rockbox threads inside one
 * OS thread. The "interrupts" (timer tick, PCM refill) run on other OS
 * threads; they and the Rockbox thread share one recursive lock.
 * disable_irq() takes the lock, enable_irq() drops it. Same scheme as
 * the 3DS port.
 */
#define HIGHEST_IRQ_LEVEL 1

int set_irq_level(int level);

#define disable_irq() \
    ((void)set_irq_level(HIGHEST_IRQ_LEVEL))

#define enable_irq()  \
    ((void)set_irq_level(0))

#define disable_irq_save() \
    set_irq_level(HIGHEST_IRQ_LEVEL)

#define restore_irq(level) \
    ((void)set_irq_level(level))

/* Idle until an emulated interrupt handler has run (or one tick passed) */
void wait_for_interrupt(void);

/* Called by an "interrupt" thread around Rockbox code */
void sim_enter_irq_handler(void);
void sim_exit_irq_handler(void);

/* Rockbox thread start-up (kernel-s60.c): call before main() */
void s60_kernel_preinit(void);
void s60_kernel_shutdown(void);

#include "system-hosted.h"

#define NEED_GENERIC_BYTESWAPS

/* ------------------------------------------------------------------
 * Open C compatibility
 *
 * Open C/PIPS is POSIX.1-2001-ish. The generic hosted file code uses a
 * few newer bits; give it what it needs.
 * ---------------------------------------------------------------- */
#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif

/* Open C has no alloca(); without this GCC would assume it returns int */
#include <stdlib.h>
#ifndef alloca
#define alloca(size) __builtin_alloca(size)
#endif

/* Open C's <limits.h> has no PATH_MAX; Symbian's KMaxFileName is 256 */
#include <limits.h>
#ifndef PATH_MAX
#define PATH_MAX 256
#endif

/* Symbian file systems (FAT on the card) have no symlinks and Open C
 * may not have lstat()/readlink(); filesystem-unix.h maps os_lstat and
 * os_readlink to these (filesystem-s60.c) */
#include <sys/types.h>
struct stat;
int s60_lstat(const char *path, struct stat *buf);
ssize_t s60_readlink(const char *path, char *buf, size_t bufsize);

#endif /* __SYSTEM_TARGET_H__ */
