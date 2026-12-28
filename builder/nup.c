/* See nup.h. SPDX-License-Identifier: GPL-3.0-or-later */
#include "nup.h"
#include "sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <zstd.h>

enum { TOC = 0x80, TITLES = 0xb0, TITLE = 0x40, DIR_SIZE = 24, FILE_SIZE = 80, MOST_RECORDS = 1 << 24, ROOM = 1 << 20 };

static int read_at(FILE *f, uint64_t at, void *out, size_t size) { return !fseeko(f, (off_t)at, SEEK_SET) && fread(out, 1, size, f) == size; }

/* The names go into paths. */
static int plain(const char *name) {
    if (!*name || *name == '.') return 0;
    for (; *name; name++)
        if (!strchr("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-", *name)) return 0;
    return 1;
}

/* The exefs folder of the newest title. A Switch 2 title (04...) comes before a Switch 1 title (01...): a Switch 2 Edition's dump has both,
   of the same version. */
static int read_program(FILE *f, Nup *nup) {
    struct { uint32_t magic, titles; uint64_t dirs, files, strings, strings_size; } toc;
    if (!read_at(f, TOC, &toc, sizeof toc) || memcmp(&toc.magic, "TOC\1", 4)) return 0;
    if (!toc.titles || toc.titles > 64 || toc.dirs > MOST_RECORDS || toc.files > MOST_RECORDS) return 0;
    uint32_t exefs = UINT32_MAX;
    uint64_t best = 0;
    for (uint32_t i = 0; i < toc.titles; i++) {
        struct { uint64_t id; uint32_t root, exefs, romfs, version; } title;
        if (!read_at(f, TITLES + i * TITLE, &title, sizeof title)) return 0;
        if (title.exefs == UINT32_MAX) continue;   /* (only data) */
        const uint64_t rank = ((uint64_t)(title.id >> 56 == 4) << 32 | title.version) + 1;
        if (rank <= best) continue;
        best = rank;
        nup->title = title.id, nup->version = title.version, exefs = title.exefs;
    }
    const uint64_t dirs = TITLES + (uint64_t)toc.titles * TITLE, files = dirs + toc.dirs * DIR_SIZE, children = files + toc.files * FILE_SIZE;
    uint32_t dir[4];   /* name, name length, first child, children */
    if (exefs >= toc.dirs || !read_at(f, dirs + (uint64_t)exefs * DIR_SIZE, dir, sizeof dir) || dir[3] > 64) return 0;
    int count = 0;
    for (uint32_t i = 0; i < dir[3]; i++) {
        struct { uint32_t name, length; uint64_t size, offset, stored; uint8_t sum[32], codec, more[15]; } file;
        _Static_assert(sizeof file == FILE_SIZE, "a file's record");
        uint32_t child;
        if (!read_at(f, children + ((uint64_t)dir[2] + i) * 4, &child, 4)) return 0;
        if (child < toc.dirs) continue;
        if (child - toc.dirs >= toc.files || !read_at(f, files + (child - toc.dirs) * FILE_SIZE, &file, sizeof file)) return 0;
        NupFile *to = &nup->files[count];
        if (count == 16 || !file.length || file.length >= sizeof to->name || !read_at(f, TOC + toc.strings + file.name, to->name, file.length)) return 0;
        to->name[file.length] = 0;
        if (!plain(to->name) || file.codec > 1) return 0;
        to->size = file.size, to->offset = file.offset, to->packed = file.codec == 1;
        to->stored = to->packed ? file.stored : file.size;
        memcpy(to->sum, file.sum, 32);
        count++;
    }
    nup->count = count;
    return count > 0;
}

int nup_open(const char *path, Nup *nup) {
    uint8_t head[TOC];
    struct stat s;
    memset(nup, 0, sizeof *nup);
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    /* (no fileno: until a program has a second thread, the SDK's header reads the number out of a FILE that the PS5 lays out otherwise) */
    const int fine = !stat(path, &s) && read_at(f, 0, head, sizeof head) && !memcmp(head, "NUP\1", 4);
    if (fine) {
        memcpy(&nup->size, head + 0x40, 8);
        nup->have = (uint64_t)s.st_size;
        read_program(f, nup);
    }
    fclose(f);
    return fine;
}

const NupFile *nup_find(const Nup *nup, const char *name) {
    for (int i = 0; i < nup->count; i++)
        if (!strcmp(nup->files[i].name, name)) return &nup->files[i];
    return NULL;
}

/* One file: NULL, or what went wrong. */
static const char *extract(FILE *in, const NupFile *file, FILE *out, uint8_t *data, uint8_t *unpacked, ZSTD_DCtx *zstd) {
    Sha256 sum;
    uint8_t is[32];
    uint64_t left = file->stored, made = 0;
    size_t state = 1;
    sha256_begin(&sum);
    /* Some dumpers pack a file and don't say so, nor how long it is then. No part of a program starts like this by itself. */
    int packed = file->packed;
    if (!packed && read_at(in, file->offset, data, 4) && !memcmp(data, "\x28\xb5\x2f\xfd", 4)) packed = 1, left += 1 << 16;
    if (fseeko(in, (off_t)file->offset, SEEK_SET)) return "it can't be read";
    if (packed) ZSTD_initDStream(zstd);
    while (left) {
        const size_t n = left < ROOM ? (size_t)left : ROOM;
        const size_t got = fread(data, 1, n, in);
        if (got != n && (!got || packed == file->packed)) return "it can't be read";
        left = got == n ? left - n : 0;
        ZSTD_inBuffer from = {data, got, 0};
        do {
            ZSTD_outBuffer to = {unpacked, ROOM, 0};
            if (packed) {
                state = ZSTD_decompressStream(zstd, &to, &from);
                if (ZSTD_isError(state)) return "it can't be unpacked";
            } else to.dst = data, to.pos = got, from.pos = got;
            made += to.pos;
            if (made > file->size) return "it is too long";
            sha256_add(&sum, to.dst, to.pos);
            if (fwrite(to.dst, 1, to.pos, out) != to.pos) return "it can't be written: is the disk full?";
            if (packed && !state) left = 0, from.pos = from.size;   /* the end of what was packed */
            if (packed && state && to.pos == ROOM) continue;
        } while (from.pos < from.size);
    }
    sha256_end(&sum, is);
    return made != file->size || (packed && state) || memcmp(is, file->sum, 32) ? "it is damaged: copy the .nup file again" : NULL;
}

int nup_extract(const char *path, const Nup *nup, const char *folder, char *why, size_t why_size) {
    const char *wrong = NULL;
    FILE *in = fopen(path, "rb");
    uint8_t *data = malloc(ROOM), *unpacked = malloc(ROOM);
    ZSTD_DCtx *zstd = ZSTD_createDCtx();
    if (!in || !data || !unpacked || !zstd) snprintf(why, why_size, "the .nup file can't be opened"), wrong = why;
    mkdir(folder, 0777);
    for (int i = 0; i < nup->count && !wrong; i++) {
        char to[700];
        snprintf(to, sizeof to, "%s/%s", folder, nup->files[i].name);
        FILE *out = fopen(to, "wb");
        wrong = out ? extract(in, &nup->files[i], out, data, unpacked, zstd) : "it can't be written: is the disk full?";
        if (out && fclose(out) && !wrong) wrong = "it can't be written: is the disk full?";
        if (wrong) snprintf(why, why_size, "%s: %s", nup->files[i].name, wrong), remove(to);
    }
    ZSTD_freeDCtx(zstd);
    free(unpacked), free(data);
    if (in) fclose(in);
    return !wrong;
}
