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
 * Loader for codecs (.codec) and plugins (.rock) on the S60 port.
 *
 * Symbian has no dlopen() for arbitrary ELF files (its DLLs are E32 images
 * that export by ordinal and have to be installed and signed). Rockbox
 * builds codecs and plugins as ordinary ARM ELF shared objects, so we load
 * them ourselves:
 *
 *   1. read the PT_LOAD segments into executable memory from
 *      RChunk::CreateLocalCode() (s60_code_alloc in the C++ shell)
 *   2. apply the REL relocations (RELATIVE, ABS32, GLOB_DAT, JUMP_SLOT)
 *   3. resolve undefined symbols against a small table of libc/libgcc
 *      functions exported by the main program
 *   4. flush the caches (User::IMB_Range via s60_code_sync)
 *
 * The objects must be linked with --hash-style=sysv (configure adds it)
 * so DT_HASH gives us the symbol count.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "config.h"
#include "system.h"
#include "file.h"
#include "debug.h"
#include "load_code.h"
#include "s60glue.h"

/* ---- minimal ELF32 definitions ---------------------------------------- */

typedef uint32_t Elf32_Addr;
typedef uint32_t Elf32_Off;
typedef uint32_t Elf32_Word;
typedef int32_t  Elf32_Sword;
typedef uint16_t Elf32_Half;

typedef struct {
    unsigned char e_ident[16];
    Elf32_Half e_type, e_machine;
    Elf32_Word e_version;
    Elf32_Addr e_entry;
    Elf32_Off  e_phoff, e_shoff;
    Elf32_Word e_flags;
    Elf32_Half e_ehsize, e_phentsize, e_phnum, e_shentsize, e_shnum, e_shstrndx;
} Elf32_Ehdr;

typedef struct {
    Elf32_Word p_type;
    Elf32_Off  p_offset;
    Elf32_Addr p_vaddr, p_paddr;
    Elf32_Word p_filesz, p_memsz, p_flags, p_align;
} Elf32_Phdr;

typedef struct {
    Elf32_Sword d_tag;
    Elf32_Word  d_val;
} Elf32_Dyn;

typedef struct {
    Elf32_Word st_name;
    Elf32_Addr st_value;
    Elf32_Word st_size;
    unsigned char st_info, st_other;
    Elf32_Half st_shndx;
} Elf32_Sym;

typedef struct {
    Elf32_Addr r_offset;
    Elf32_Word r_info;
} Elf32_Rel;

#define ET_DYN      3
#define EM_ARM      40
#define PT_LOAD     1
#define PT_DYNAMIC  2

#define DT_NULL     0
#define DT_PLTRELSZ 2
#define DT_HASH     4
#define DT_STRTAB   5
#define DT_SYMTAB   6
#define DT_RELA     7
#define DT_REL      17
#define DT_RELSZ    18
#define DT_JMPREL   23

#define SHN_UNDEF   0
#define ELF32_R_SYM(i)  ((i) >> 8)
#define ELF32_R_TYPE(i) ((i) & 0xff)

#define R_ARM_NONE      0
#define R_ARM_ABS32     2
#define R_ARM_GLOB_DAT  21
#define R_ARM_JUMP_SLOT 22
#define R_ARM_RELATIVE  23

/* ---- symbols the main program provides -------------------------------- */

#include <ctype.h>
#include <setjmp.h>
#include <errno.h>

/* Codecs and plugins reach Rockbox through their API tables, but the
 * compiler and the C headers still make them call a few C library
 * functions directly (-lgcc is linked into each .codec/.rock, so libgcc
 * helpers never show up here). This is what the Open C build of every
 * codec and plugin imports, plus the common string functions. Every
 * entry must be a real Open C export: Symbian can't leave an import
 * unresolved, so no weak references here. */
extern int *__errno(void);       /* Open C's errno */

struct host_symbol {
    const char *name;
    void *addr;
};

#define HOST_SYM(s) { #s, (void *)s }

/* ctype and setjmp may be macros; take the functions' addresses */
static int host_isspace(int c)  { return isspace(c); }
static int host_isdigit(int c)  { return isdigit(c); }
static int host_isalnum(int c)  { return isalnum(c); }
static int host_isalpha(int c)  { return isalpha(c); }
static int host_isupper(int c)  { return isupper(c); }
static int host_islower(int c)  { return islower(c); }
static int host_isxdigit(int c) { return isxdigit(c); }
static int host_isprint(int c)  { return isprint(c); }
static int host_ispunct(int c)  { return ispunct(c); }
static int host_isgraph(int c)  { return isgraph(c); }
static int host_iscntrl(int c)  { return iscntrl(c); }
static int host_tolower(int c)  { return tolower(c); }
static int host_toupper(int c)  { return toupper(c); }

#define HOST_FN(s) { #s, (void *)host_##s }

static const struct host_symbol host_symbols[] = {
    HOST_SYM(memcpy), HOST_SYM(memmove), HOST_SYM(memset), HOST_SYM(memcmp),
    HOST_SYM(strlen), HOST_SYM(strcmp), HOST_SYM(strncmp), HOST_SYM(strcpy),
    HOST_SYM(strncpy), HOST_SYM(strchr), HOST_SYM(strrchr), HOST_SYM(strcat),
    HOST_SYM(strerror), HOST_SYM(strcoll),
    HOST_SYM(abs), HOST_SYM(labs), HOST_SYM(llabs), HOST_SYM(qsort),
    HOST_SYM(printf),
    HOST_FN(isspace), HOST_FN(isdigit), HOST_FN(isalnum), HOST_FN(isalpha),
    HOST_FN(isupper), HOST_FN(islower), HOST_FN(isxdigit), HOST_FN(isprint),
    HOST_FN(ispunct), HOST_FN(isgraph), HOST_FN(iscntrl),
    HOST_FN(tolower), HOST_FN(toupper),
    /* plugin_crt0.c's exit(): both ends must be the same C library's */
    { "setjmp",  (void *)setjmp },
    { "longjmp", (void *)longjmp },
    HOST_SYM(__errno),
};

static void *resolve_host_symbol(const char *name)
{
    for (size_t i = 0; i < ARRAYLEN(host_symbols); i++)
        if (!strcmp(host_symbols[i].name, name))
            return host_symbols[i].addr;
    return NULL;
}

/* ---- loaded object ---------------------------------------------------- */

struct s60_so {
    unsigned char *base;     /* where vaddr 0 landed */
    void          *alloc;    /* what s60_code_alloc returned */
    size_t         size;
    const Elf32_Sym *symtab;
    const char      *strtab;
    unsigned int     nsyms;
};

static void *find_symbol(const struct s60_so *so, const char *name)
{
    for (unsigned int i = 1; i < so->nsyms; i++)
    {
        const Elf32_Sym *s = &so->symtab[i];
        if (s->st_shndx != SHN_UNDEF && !strcmp(so->strtab + s->st_name, name))
            return so->base + s->st_value;
    }
    return NULL;
}

static bool relocate(struct s60_so *so, const Elf32_Rel *rel, size_t relsz)
{
    for (size_t i = 0; i < relsz / sizeof(Elf32_Rel); i++)
    {
        uint32_t *where = (uint32_t *)(so->base + rel[i].r_offset);
        unsigned int type = ELF32_R_TYPE(rel[i].r_info);
        unsigned int symi = ELF32_R_SYM(rel[i].r_info);
        uint32_t S = 0;

        if (type == R_ARM_NONE)
            continue;

        if (symi)
        {
            const Elf32_Sym *sym = &so->symtab[symi];
            const char *name = so->strtab + sym->st_name;
            if (sym->st_shndx != SHN_UNDEF)
                S = (uint32_t)(so->base + sym->st_value);
            else if (!(S = (uint32_t)resolve_host_symbol(name)))
            {
                s60_logf("rockbox: lc_open: unresolved symbol '%s'\n", name);
                return false;
            }
        }

        switch (type)
        {
        case R_ARM_RELATIVE:  *where += (uint32_t)so->base; break;
        case R_ARM_ABS32:     *where += S;                  break;
        case R_ARM_GLOB_DAT:
        case R_ARM_JUMP_SLOT: *where  = S;                  break;
        default:
            s60_logf("rockbox: lc_open: unsupported relocation %u\n", type);
            return false;
        }
    }
    return true;
}

void *lc_open(const char *filename, unsigned char *buf, size_t buf_size)
{
    (void)buf; (void)buf_size; /* we load into our own code chunk */

    struct s60_so *so = NULL;
    Elf32_Phdr *ph = NULL;
    Elf32_Ehdr eh;

    int fd = open(filename, O_RDONLY);
    if (fd < 0)
    {
        s60_logf("rockbox: lc_open can't open %s\n", filename);
        return NULL;
    }

    if (read(fd, &eh, sizeof(eh)) != sizeof(eh) ||
        memcmp(eh.e_ident, "\177ELF", 4) || eh.e_ident[4] != 1 /* 32 bit */ ||
        eh.e_type != ET_DYN || eh.e_machine != EM_ARM ||
        eh.e_phentsize != sizeof(Elf32_Phdr))
    {
        s60_logf("rockbox: lc_open: %s is not an ARM shared object\n", filename);
        goto fail;
    }

    size_t phsize = eh.e_phnum * sizeof(Elf32_Phdr);
    ph = malloc(phsize);
    if (!ph || lseek(fd, eh.e_phoff, SEEK_SET) != (off_t)eh.e_phoff ||
        read(fd, ph, phsize) != (ssize_t)phsize)
        goto fail;

    /* address span of all PT_LOAD segments */
    uint32_t lo = UINT32_MAX, hi = 0;
    const Elf32_Phdr *dyn = NULL;
    for (int i = 0; i < eh.e_phnum; i++)
    {
        if (ph[i].p_type == PT_LOAD)
        {
            if (ph[i].p_vaddr < lo)
                lo = ph[i].p_vaddr;
            if (ph[i].p_vaddr + ph[i].p_memsz > hi)
                hi = ph[i].p_vaddr + ph[i].p_memsz;
        }
        else if (ph[i].p_type == PT_DYNAMIC)
            dyn = &ph[i];
    }
    if (lo >= hi || !dyn)
        goto fail;

    so = calloc(1, sizeof(*so));
    if (!so)
        goto fail;

    so->size = hi - lo;
    so->alloc = s60_code_alloc(so->size);
    if (!so->alloc)
    {
        s60_logf("rockbox: lc_open: no code memory for %s (%lu bytes)\n",
               filename, (unsigned long)so->size);
        goto fail;
    }
    so->base = (unsigned char *)so->alloc - lo;
    memset(so->alloc, 0, so->size);   /* also clears .bss */

    for (int i = 0; i < eh.e_phnum; i++)
    {
        if (ph[i].p_type != PT_LOAD || !ph[i].p_filesz)
            continue;
        if (lseek(fd, ph[i].p_offset, SEEK_SET) != (off_t)ph[i].p_offset ||
            read(fd, so->base + ph[i].p_vaddr, ph[i].p_filesz)
                != (ssize_t)ph[i].p_filesz)
            goto fail;
    }

    /* walk the dynamic section */
    const Elf32_Rel *rel = NULL, *jmprel = NULL;
    size_t relsz = 0, jmprelsz = 0;
    const uint32_t *hash = NULL;
    for (const Elf32_Dyn *d = (const Elf32_Dyn *)(so->base + dyn->p_vaddr);
         d->d_tag != DT_NULL; d++)
    {
        void *p = so->base + d->d_val;
        switch (d->d_tag)
        {
        case DT_SYMTAB:   so->symtab = p;        break;
        case DT_STRTAB:   so->strtab = p;        break;
        case DT_HASH:     hash = p;              break;
        case DT_REL:      rel = p;               break;
        case DT_RELSZ:    relsz = d->d_val;      break;
        case DT_JMPREL:   jmprel = p;            break;
        case DT_PLTRELSZ: jmprelsz = d->d_val;   break;
        case DT_RELA:
            s60_logf("rockbox: lc_open: RELA relocations not supported\n");
            goto fail;
        }
    }
    if (!so->symtab || !so->strtab || !hash)
    {
        s60_logf("rockbox: lc_open: %s has no DT_HASH (link with --hash-style=sysv)\n",
               filename);
        goto fail;
    }
    so->nsyms = hash[1]; /* nchain == number of dynamic symbols */

    if ((rel && !relocate(so, rel, relsz)) ||
        (jmprel && !relocate(so, jmprel, jmprelsz)))
        goto fail;

    s60_code_sync(so->alloc, so->size);
    s60_logf("rockbox: loaded %s at %p (%lu bytes)\n", filename, so->alloc,
             (unsigned long)so->size);

    free(ph);
    close(fd);
    return so;

fail:
    if (so)
    {
        if (so->alloc)
            s60_code_free(so->alloc);
        free(so);
    }
    free(ph);
    close(fd);
    return NULL;
}

void *lc_get_header(void *handle)
{
    struct s60_so *so = handle;
    void *hdr = find_symbol(so, "__header");
    if (!hdr)
        hdr = find_symbol(so, "___header");
    return hdr;
}

void lc_close(void *handle)
{
    struct s60_so *so = handle;
    if (!so)
        return;
    s60_code_free(so->alloc);
    free(so);
}
