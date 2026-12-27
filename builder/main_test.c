/* The console's part of main.c for main_test.py: X is pressed while TEST/x exists, up and down once for each file of that name, and the build only copies TEST/built. */
#include "build.h"
#include "screen.h"
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int is(const char *path) { struct stat s; return !stat(path, &s); }
int sceKernelUsleep(unsigned us) { return usleep(us / 25); }
int sceKernelDebugOutText(int c, const char *t) { (void)c; return fputs(t, stdout), fflush(stdout); }
size_t sceKernelGetDirectMemorySize(void) { return 12ul << 30; }
int sceKernelAvailableDirectMemorySize(int64_t a, int64_t b, size_t c, int64_t *p, size_t *s) { (void)a; (void)b; (void)c; *p = 0; *s = 5ul << 30; return 0; }
int sceUserServiceInitialize(const void *o) { (void)o; return 0; }
int sceUserServiceGetInitialUser(int *u) { *u = 1; return 0; }
int scePadInit(void) { return 0; }
int scePadOpen(int a, int b, int c, const void *d) { (void)a; (void)b; (void)c; (void)d; return 7; }
int scePadRead(int p, void *s, int n) {
    (void)p; (void)n;
    memset(s, 0, 120);
    *(int *)((char *)s + 76) = 1;
    static int was = 1;   /* nothing is pressed at the first read, or at the one after an arrow, as with a finger */
    if (was) { was = 0; return 1; }
    if (is(TEST "/x")) *(unsigned *)s = 0x4000;
    if (is(TEST "/down")) *(unsigned *)s = 0x40, remove(TEST "/down");
    if (is(TEST "/up")) *(unsigned *)s = 0x10, remove(TEST "/up");
    was = *(unsigned *)s == 0x40 || *(unsigned *)s == 0x10;
    return 1;
}
int screen_open(const char **s) { *s = "none"; return 0; }
int screen_show(const uint32_t *p) {
    FILE *f = fopen(TEST "/screen.part", "wb");
    if (f) fwrite(p, 4, SCREEN_WIDTH * SCREEN_HEIGHT, f), fclose(f);
    return rename(TEST "/screen.part", TEST "/screen.rgba");
}
void build_progress(BuildProgress *o) { memset(o, 0, sizeof *o); }
int build_run(const BuildPlan *p) {
    char path[700], data[100];
    printf("BUILD port %s exefs %s work %s\n", p->port, p->exefs, p->work);
    snprintf(path, sizeof path, "%s/args.txt", p->port);
    if (!is(path)) return 0;
    FILE *in = fopen(TEST "/built", "rb"), *out = (snprintf(path, sizeof path, "%s/game_code.so", p->work), fopen(path, "wb"));
    if (!in || !out) return 0;
    fwrite(data, 1, fread(data, 1, sizeof data, in), out);
    return fclose(in), !fclose(out);
}
