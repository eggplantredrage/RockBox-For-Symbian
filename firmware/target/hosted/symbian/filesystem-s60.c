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
 * OS file helpers for the S60 port. Replaces target/hosted/filesystem-unix.c,
 * which needs statfs(), dirfd() and inode numbers that Open C either lacks
 * or fakes. The generic filesystem-app.c sits on top of this.
 *
 * Paths reach us as "E:/..." (PIVOT_ROOT in the config). The memory card
 * is FAT: case-insensitive, no links, no inode numbers, so files are
 * compared by their normalised path.
 */
#define RB_FILESYSTEM_OS
#include <sys/stat.h>
#include <sys/types.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <utime.h>
#include <unistd.h>
#include "config.h"
#include "system.h"
#include "file.h"
#include "dir.h"
#include "mv.h"
#include "debug.h"
#include "pathfuncs.h"
#include "string-extra.h"

int os_volume_path(IF_MV(int volume, ) char *buffer, size_t bufsize);

int os_modtime(const char *path, time_t modtime)
{
    struct utimbuf times =
    {
        .actime = modtime,
        .modtime = modtime,
    };

    return utime(path, &times);
}

off_t os_ffilesize(int osfd)
{
    struct stat sb;

    if (!os_fstat(osfd, &sb))
        return sb.st_size;
    else
        return -1;
}

/* Without inode numbers there is no way to tell from two descriptors.
 * Only filesystem-app.c's samedir() uses this, and directory fds are
 * fake here (see os_opendir_and_fd), so just say "different". */
int os_fsamefile(int osfd1, int osfd2)
{
    (void)osfd1; (void)osfd2;
    return 0;
}

/* Normalise a path for comparison: one '/' separator, lowercase,
 * "." and ".." resolved, no trailing separator. */
static void normalise_path(const char *in, char *out, size_t outsize)
{
    size_t len = 0;

    while (*in && len + 1 < outsize)
    {
        while (*in == '/' || *in == '\\')
            in++;
        if (!*in)
            break;

        const char *comp = in;
        while (*in && *in != '/' && *in != '\\')
            in++;
        size_t clen = in - comp;

        if (clen == 1 && comp[0] == '.')
            continue;

        if (clen == 2 && comp[0] == '.' && comp[1] == '.')
        {
            /* drop the last component, but never the drive */
            while (len > 0 && out[len - 1] != '/')
                len--;
            if (len > 0)
                len--;
            if (len == 0 && out[0] && out[1] == ':')
                len = 2;
            continue;
        }

        if (len > 0 && len + 1 < outsize)
            out[len++] = '/';
        for (size_t i = 0; i < clen && len + 1 < outsize; i++)
            out[len++] = tolower((unsigned char)comp[i]);
    }

    out[len] = '\0';
}

int os_relate(const char *ospath1, const char *ospath2)
{
    if (!ospath2 || !*ospath2)
    {
        errno = ospath2 ? ENOENT : EFAULT;
        return -1;
    }

    struct stat sb;
    if (os_stat(ospath1, &sb))
        return -2;

    char p1[MAX_PATH], p2[MAX_PATH];
    normalise_path(ospath1, p1, sizeof(p1));
    normalise_path(ospath2, p2, sizeof(p2));

    size_t l1 = strlen(p1);

    if (!strcmp(p1, p2))
        return RELATE_SAME;

    if (!strncmp(p1, p2, l1) && p2[l1] == '/')
        return RELATE_PREFIX;

    return RELATE_DIFFERENT;
}

bool os_file_exists(const char *ospath)
{
    struct stat sb;
    return os_stat(ospath, &sb) == 0;
}

int os_opendirfd(const char *osdirname)
{
    /* Symbian can't open() a directory */
    (void)osdirname;
    errno = EISDIR;
    return -1;
}

int os_opendir_and_fd(const char *osdirname, DIR **osdirpp, int *osfdp)
{
    *osdirpp = os_opendir(osdirname);
    *osfdp = -1;

    if (!*osdirpp)
        return -1;

    /* rc 0: the (fake) fd is not ours to close */
    return 0;
}

/* do we really need this in the app? (in the sim, yes) */
void volume_size(IF_MV(int volume,) sector_t *sizep, sector_t *freep)
{
    /* TODO: RFs::Volume() via the C++ shell. Open C has no statfs(). */
    IF_MV((void)volume;)
    if (sizep)
        *sizep = 0;
    if (freep)
        *freep = 0;
}

/* ---- missing POSIX bits (see system-target.h) ------------------------- */

int s60_lstat(const char *path, struct stat *buf)
{
    return stat(path, buf);
}

ssize_t s60_readlink(const char *path, char *buf, size_t bufsize)
{
    (void)path; (void)buf; (void)bufsize;
    errno = EINVAL;  /* "not a symbolic link" */
    return -1;
}
