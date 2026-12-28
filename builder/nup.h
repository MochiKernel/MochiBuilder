#pragma once
/* Reads the game's program out of a .nup file (a decrypted dump: titles, each with an exefs and a romfs folder).
   The layout is described in ps5-kit's nx2/nup.py. SPDX-License-Identifier: GPL-3.0-or-later */
#include <stddef.h>
#include <stdint.h>

typedef struct { char name[64]; uint64_t size, offset, stored; uint8_t sum[32]; int packed; } NupFile;
typedef struct {
    uint64_t size, have;   /* the size the file says it should have, and the size it has: smaller while it is copied */
    uint64_t title;        /* the newest title in it that has a program */
    uint32_t version;
    int count;             /* files of its program; 0 as long as their names can't be read yet */
    NupFile files[16];
} Nup;

int nup_open(const char *path, Nup *nup);   /* 1 if this is a .nup file, also if it is not complete */
const NupFile *nup_find(const Nup *nup, const char *name);
/* Writes the program's files into folder and compares each with its SHA-256. 0 and the reason in why if something is wrong. */
int nup_extract(const char *path, const Nup *nup, const char *folder, char *why, size_t why_size);
