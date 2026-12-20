/*
 * Prefix header for every Rockbox C file in the S60 build (configure adds
 * it with --include=). It stands in for the -include gcce.h the S60 SDK
 * gives its own GCCE compiles.
 *
 * Copyright (C) 2026 Kevin LeBlanc (eggplant48)
 * GPL v2 or later, see the Rockbox COPYING file.
 */
#ifndef S60_PREFIX_H
#define S60_PREFIX_H

/* gcce.h spells IMPORT_C/EXPORT_C and friends with __declspec(), which
 * only Symbian's arm-none-symbianelf GCC understands. For an ordinary
 * ELF compiler they can be empty: calls into Open C's DLLs are tied up
 * to the import stubs (.dso) by the Symbian linker and elf2e32, not by
 * the compiler. */
#ifndef __ASSEMBLER__   /* assembly sources get nothing from it */
#ifndef __declspec
#define __declspec(x)
#endif

/* configure also passes these as empty -D's; let gcce.h define them */
#undef IMPORT_C
#undef EXPORT_C
#include <gcce/gcce.h>
#endif

#endif /* S60_PREFIX_H */
