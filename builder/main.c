/* The Builder: waits for a game's .nup file, builds the game's code out of it on this console, and says when the game can be opened.
   A game's app brings what is to be known about the game in its folder mochi/ (see port.py, recipe). SPDX-License-Identifier: GPL-3.0-or-later */
#include "build.h"
#include "draw.h"
#include "hash_file.h"
#include "nup.h"
#include "screen.h"
#include "ui.h"

#include <dirent.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

int sceKernelUsleep(unsigned int microseconds);
int sceKernelDebugOutText(int channel, const char *text);
size_t sceKernelGetDirectMemorySize(void);
int sceKernelAvailableDirectMemorySize(int64_t start, int64_t end, size_t align, int64_t *physical, size_t *size);
int sceUserServiceInitialize(const void *options);
int sceUserServiceGetInitialUser(int *user);
int scePadInit(void);
int scePadOpen(int user, int type, int index, const void *options);
int scePadRead(int pad, void *samples, int count);

#define GB 1073741824.0
#ifndef FOLDER   /* (a test on a computer has its own) */
#define FOLDER "/data/mochi"
#define APP "/app0"
#define HOMEBREW "/data/homebrew"
#endif
#define NAME "Builder"
#define BY "by MochiKernel"
enum { THREADS = 12, PACE = 21, GAMES = 8, FORMAT = 2 };

/* A game it can build: game.txt. */
typedef struct {
    char path[300];                                           /* where that is */
    char folder[64], name[64], version_name[32], also[128];   /* folder: its name in FOLDER; also: another folder to look in */
    char needs[64];                                           /* a file in its folder that game.py makes: without it the game is not built */
    int format;                                               /* more than FORMAT: made for a newer Builder */
    char main_sum[65];                                        /* SHA-256 of its program */
    uint64_t title, result, result_size;                      /* result: hash_file of the game_code.so that comes out, with the lifter of that sum; size 0: not known */
    char lifter[65];
    uint32_t version;
    double begin, compile, bytes, pace[PACE];                 /* seconds before the first file and compiling, bytes of C, share of the time at each 1/20 of them */
} Game;
typedef struct { char path[600], name[96], state[96]; Nup nup; const Game *game; int kind; } Found;

static Game games[GAMES];
static int game_count;
static FILE *log_file;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER, log_lock = PTHREAD_MUTEX_INITIALIZER;
static Ui ui = {.title = NAME, .by = BY};   /* with lock */
static char subtitle[128];
static Found chosen;
static double start;

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}
static size_t mapped(void) { /* direct memory in use, about: all but the largest free piece */
    int64_t at = 0;
    size_t largest = 0;
    const size_t total = sceKernelGetDirectMemorySize();
    return sceKernelAvailableDirectMemorySize(0, (int64_t)total, 0x10000, &at, &largest) ? 0 : total - largest;
}
static size_t spare(void) { return sceKernelGetDirectMemorySize() - mapped(); }
static void say(const char *text) {
    char line[940];
    snprintf(line, sizeof line, "[builder] %6.1f %.900s\n", now() - start, text);
    sceKernelDebugOutText(0, line);
    if (!log_file) return;
    pthread_mutex_lock(&log_lock);
    fputs(line + 10, log_file);
    fflush(log_file);
    pthread_mutex_unlock(&log_lock);
}
__attribute__((format(printf, 1, 2))) static void sayf(const char *format, ...) {
    char text[900];
    va_list list;
    va_start(list, format);
    vsnprintf(text, sizeof text, format, list);
    va_end(list);
    say(text);
}

/* Games */
static void read_game(const char *folder) {
    char path[320], line[600];
    if (game_count == GAMES) return;
    Game *g = &games[game_count];
    snprintf(path, sizeof path, "%s/game.txt", folder);
    FILE *f = fopen(path, "r");
    if (!f) return;
    memset(g, 0, sizeof *g);
    snprintf(g->path, sizeof g->path, "%s", folder);
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *value = strchr(line, '=');
        if (!value) continue;
        *value++ = 0;
        unsigned long long a = 0, b = 0;
        if (!strcmp(line, "folder")) snprintf(g->folder, sizeof g->folder, "%s", value);
        else if (!strcmp(line, "lifter")) snprintf(g->lifter, sizeof g->lifter, "%s", value);
        else if (!strcmp(line, "format")) g->format = atoi(value);
        else if (!strcmp(line, "name")) snprintf(g->name, sizeof g->name, "%s", value);
        else if (!strcmp(line, "version_name")) snprintf(g->version_name, sizeof g->version_name, "%s", value);
        else if (!strcmp(line, "needs")) snprintf(g->needs, sizeof g->needs, "%s", value);
        else if (!strcmp(line, "also")) snprintf(g->also, sizeof g->also, "%s", value);
        else if (!strcmp(line, "main")) snprintf(g->main_sum, sizeof g->main_sum, "%s", value);
        else if (!strcmp(line, "title") && sscanf(value, "%llx", &a) == 1) g->title = a;
        else if (!strcmp(line, "version") && sscanf(value, "%llu", &a) == 1) g->version = (uint32_t)a;
        else if (!strcmp(line, "result") && sscanf(value, "%llx %llu", &a, &b) == 2) g->result = a, g->result_size = b;
        else if (!strcmp(line, "time")) sscanf(value, "%lf %lf %lf", &g->begin, &g->compile, &g->bytes);
        else if (!strcmp(line, "pace")) for (int i = 0, n = 0; i < PACE && sscanf(value += n, "%lf%n", &g->pace[i], &n) == 1;) i++;
    }
    fclose(f);
    if (!*g->folder || strspn(g->folder, "abcdefghijklmnopqrstuvwxyz0123456789-") != strlen(g->folder) || !*g->name || !g->title) return;
    for (int i = 0; i < game_count; i++)
        if (!strcmp(games[i].folder, g->folder) && games[i].version == g->version) return;   /* (the game's own app comes first) */
    game_count++;
}
/* The games whose apps are here: in the usual folder, and those that put a copy of their mochi/ in ours because they lie elsewhere. */
static void read_games(void) {
    static const char *const places[][2] = {{HOMEBREW, "/mochi"}, {FOLDER "/games", ""}};
    game_count = 0;
    for (int i = 0; i < 2; i++) {
        DIR *d = opendir(places[i][0]);
        for (struct dirent *e; d && (e = readdir(d));) {
            char path[300];
            if (e->d_name[0] != '.' && snprintf(path, sizeof path, "%s/%s%s", places[i][0], e->d_name, places[i][1]) < (int)sizeof path) read_game(path);
        }
        if (d) closedir(d);
    }
}
static const char *line_of(const char *path, char *line, int size) { /* a file's first line, or "" */
    FILE *f = fopen(path, "r");
    if (!f || !fgets(line, size, f)) *line = 0;
    if (f) fclose(f);
    line[strcspn(line, "\r\n")] = 0;
    return line;
}
static int is_known(const Game *g) { /* can its result be compared? */
    char sum[80];
    if (!g->result_size) return 0;
    if (!strcmp(line_of(APP "/lifter/version.txt", sum, sizeof sum), g->lifter)) return 1;
    FILE *f = fopen(APP "/same-lifters.txt", "r");   /* older ones that gave the same C */
    int same = 0;
    while (f && !same && fgets(sum, sizeof sum, f)) sum[strcspn(sum, " \r\n")] = 0, same = *sum && !strcmp(sum, g->lifter);
    if (f) fclose(f);
    return same;
}
/* done.txt in the game's folder: what game_code.so was made with. A new lifter alone does not make it old. */
static void done_text(const Game *g, char *out, size_t size) {
    char path[340], version[80];
    snprintf(path, sizeof path, "%s/port/version.txt", g->path);
    snprintf(out, size, "%s %s", line_of(path, version, sizeof version), g->main_sum);
}
static int is_built(const Game *g) {
    char path[200], want[200], have[200];
    struct stat s;
    snprintf(path, sizeof path, FOLDER "/%s/game_code.so", g->folder);
    if (stat(path, &s) || s.st_size < 1) return 0;
    snprintf(path, sizeof path, FOLDER "/%s/%s", g->folder, g->needs);
    if (*g->needs && stat(path, &s)) return 0;
    snprintf(path, sizeof path, FOLDER "/%s/done.txt", g->folder);
    done_text(g, want, sizeof want);
    return !strcmp(want, line_of(path, have, sizeof have));
}

/* The .nup files in a folder. */
static int look(const char *folder, Found *found, int count) {
    DIR *d = opendir(folder);
    for (struct dirent *e; d && count < 4 && (e = readdir(d));) {
        const size_t length = strlen(e->d_name);
        Found *to = &found[count];
        if (length < 5 || e->d_name[0] == '.' || strcasecmp(e->d_name + length - 4, ".nup")) continue;
        snprintf(to->path, sizeof to->path, "%s/%s", folder, e->d_name);
        const int fine = nup_open(to->path, &to->nup);
        const Nup *n = &to->nup;
        const Game *same = NULL;   /* the game, maybe in another version */
        to->game = NULL;
        for (int i = 0; fine && n->count && i < game_count; i++) {
            char sum[65] = "";
            const NupFile *main = nup_find(n, "main");
            if (games[i].title != n->title) continue;
            same = &games[i];
            for (int j = 0; main && j < 32; j++) snprintf(sum + j * 2, 3, "%02x", main->sum[j]);
            if (games[i].version == n->version && !strcmp(sum, games[i].main_sum)) to->game = &games[i];
        }
        int again = 0;
        for (int i = 0; to->game && i < count; i++) again |= found[i].game == to->game;
        if (again) continue;
        char *state = to->state;
        const size_t room = sizeof to->state;
        if (to->game) snprintf(to->name, sizeof to->name, "%s %s", to->game->name, to->game->version_name);
        else if (length > 44) snprintf(to->name, sizeof to->name, "%.40s...", e->d_name);
        else snprintf(to->name, sizeof to->name, "%s", e->d_name);
        if (!fine || n->have < n->size) {
            to->kind = GAME_BUSY;   /* (a file that has just begun has no head yet) */
            snprintf(state, room, "Copying, %d%%", fine && n->size ? (int)(n->have * 100 / n->size) : 0);
        } else if (to->game && to->game->format > FORMAT) {
            to->kind = GAME_REFUSED;
            snprintf(state, room, "Needs a newer Mochi Builder");
        } else if (to->game) {
            to->kind = is_built(to->game) ? GAME_BUILT : GAME_READY;
            snprintf(state, room, "%s", to->kind == GAME_BUILT ? "Built already" : "Ready to build");
        } else {
            to->kind = GAME_REFUSED;
            if (same) snprintf(state, room, "Needs version %s", same->version_name);
            else snprintf(state, room, "%s", n->count ? "Its app is not installed, or not supported" : "Not readable");
        }
        count++;
    }
    if (d) closedir(d);
    return count;
}
/* All that are there, the ones that can be built first. The user's choice stays on its file; before one is made, it is the first. */
static char choice[600];
static int first_kinds(const void *a, const void *b) {
    const Found *x = a, *y = b;
    return x->kind != y->kind ? x->kind - y->kind : strcmp(x->name, y->name);
}
static void look_everywhere(Found *found, Find *find) {
    read_games();
    int count = look(FOLDER, found, 0);
    for (int i = 0; i < game_count; i++)
        if (*games[i].also) count = look(games[i].also, found, count);
    qsort(found, (size_t)count, sizeof *found, first_kinds);
    find->game_count = count;
    find->chosen = count ? 0 : -1;
    for (int i = 0; i < count; i++) {
        snprintf(find->games[i].name, sizeof find->games[i].name, "%s", found[i].name);
        snprintf(find->games[i].state, sizeof find->games[i].state, "%s", found[i].state);
        find->games[i].kind = found[i].kind;
        if (!strcmp(found[i].path, choice)) find->chosen = i;
    }
}
/* What X does, or why it does nothing. */
static void advise(const Found *found, Find *find) {
    char *to = find->status;
    const size_t size = sizeof find->status;
    if (find->chosen < 0) { snprintf(to, size, "Waiting for a .nup file"); return; }
    const Found *f = &found[find->chosen];
    if (f->kind == GAME_READY) snprintf(to, size, "Press X to build %s. It takes about %.0f minutes.", f->game->name, (f->game->begin + f->game->compile) / 60 + 1);
    else if (f->kind == GAME_BUILT) snprintf(to, size, "Close this app and open the game.");
    else if (f->kind == GAME_BUSY) snprintf(to, size, "Wait until the file is copied");
    else snprintf(to, size, "This file can't be built here");
}

/* The controller of the user who started the app: which of these buttons were pressed since the last call? */
enum { UP = 0x10, DOWN = 0x40, CROSS = 0x4000 };
static int pressed(void) {
    typedef struct { uint32_t buttons; uint8_t more[72]; int32_t connected; uint8_t rest[40]; } Sample;
    _Static_assert(sizeof(Sample) == 120, "the console's samples have 120 bytes");
    enum { TAKEN = (int)0x80000000 };   /* taken: the system uses the controller itself */
    static int pad = -1, ready, held = UP | DOWN | CROSS;
    static Sample samples[64];
    int user = 0, result = 0;
    if (!ready) ready = 1, sceUserServiceInitialize(NULL), scePadInit();
    if (pad < 0 && (sceUserServiceGetInitialUser(&user) < 0 || (pad = scePadOpen(user, 0, 0, NULL)) < 0)) return 0;
    const int count = scePadRead(pad, samples, 64);
    for (int i = 0; i < count && i < 64; i++) {
        if (!samples[i].connected || samples[i].buttons & (uint32_t)TAKEN) continue;
        const int down = (int)samples[i].buttons & (UP | DOWN | CROSS);
        result |= down & ~held;
        held = down;
    }
    return result;
}

/* The build */
static void step(int number, int state, const char *text) {
    if (number < 0 || number >= ui.step_count) return;
    pthread_mutex_lock(&lock);
    ui.steps[number].state = state;
    snprintf(ui.steps[number].result, sizeof ui.steps[number].result, "%s", text);
    pthread_mutex_unlock(&lock);
}
static void build_step(int number, int state, const char *text) { step(number + 1, state, text); }

static const char *build(void) { /* NULL, or what went wrong */
    static char folder[200], program[240], port[340], why[400];
    char text[300], path[400];
    const Game *g = chosen.game;
    snprintf(folder, sizeof folder, FOLDER "/%s", g->folder);
    snprintf(program, sizeof program, "%s/exefs", folder);
    snprintf(port, sizeof port, "%s/port", g->path);
    mkdir(folder, 0777);
    const double from = now();
    step(0, STEP_RUNNING, "");
    if (!nup_extract(chosen.path, &chosen.nup, program, why, sizeof why)) return sayf("%s", why), step(0, STEP_FAILED, "failed"), why;
    sayf("the program is read and as it should be, %.1f s", now() - from);
    snprintf(text, sizeof text, "%.0f s", now() - from);
    step(0, STEP_DONE, text);

    const BuildPlan plan = {APP, port, program, folder, THREADS, say, build_step, spare, chosen.path};
    if (!build_run(&plan)) return "Something failed. The reason is in " FOLDER "/builder.txt";
    uint64_t size;
    snprintf(path, sizeof path, "%s/game_code.so", folder);
    const uint64_t sum = hash_file(path, &size);
    sayf("game_code.so: %016llx, %llu bytes, should be %016llx, %llu", (unsigned long long)sum, (unsigned long long)size, (unsigned long long)g->result,
         (unsigned long long)g->result_size);
    if (!is_known(g)) say("(no known result for this lifter: not compared)");
    else if (sum != g->result || size != g->result_size) return "The result is not as it should be. Please report it.";
    snprintf(path, sizeof path, "%s/done.txt", folder);
    done_text(g, text, sizeof text);
    FILE *f = fopen(path, "w");
    if (!f || fputs(text, f) < 0) say("done.txt can't be written");
    if (f) fclose(f);
    for (int i = 0; i < chosen.nup.count; i++) {   /* our own copies of the program */
        snprintf(path, sizeof path, "%s/%s", program, chosen.nup.files[i].name);
        unlink(path);
    }
    rmdir(program);
    return NULL;
}
static void *work(void *unused) {
    (void)unused;
    const char *wrong = build();
    sayf("%s after %.1f s", wrong ? "FAILED" : "finished", now() - start);
    pthread_mutex_lock(&lock);
    ui.failed = !!wrong;
    ui.finished = 1;
    if (wrong) snprintf(ui.status, sizeof ui.status, "%s", wrong);
    else {
        ui.share = 1;
        snprintf(subtitle, sizeof subtitle, "%s is ready", chosen.name);
        snprintf(ui.status, sizeof ui.status, "Finished. Close this app and open the game.");
    }
    pthread_mutex_unlock(&lock);
    return NULL;
}

/* With lock. The files differ much in how long they take, so the time comes from a build that was measured. */
static void show_progress(const BuildProgress *p) {
    const Game *g = chosen.game;
    const double at = g->bytes ? 20.0 * (double)p->bytes_done / g->bytes : 0, all = g->begin + g->compile;
    const int i = at >= 19 ? 19 : (int)at;
    const double part = at >= 20 ? 1 : g->pace[i] + (g->pace[i + 1] - g->pace[i]) * (at - i);
    double left;
    if (!p->files) {
        left = all - ui.seconds;
        if (left < g->compile) left = g->compile;
    } else left = (1 - part) * ((1 - part) * g->compile + (part > 0 ? p->compile_seconds : 0));   /* the measured time, and more and more this build's own */
    const double share = 0.99 * (1 - left / all);
    if (share > ui.share) ui.share = share;
    if (ui.steps[1 + BUILD_TRANSLATE].state == STEP_RUNNING && p->functions_all)
        snprintf(ui.steps[1 + BUILD_TRANSLATE].result, sizeof ui.steps[0].result, "%ld of %ld functions", p->functions, p->functions_all);
    if (ui.steps[1 + BUILD_COMPILE].state == STEP_RUNNING && p->files)
        snprintf(ui.steps[1 + BUILD_COMPILE].result, sizeof ui.steps[0].result, "%.0f of %.0f MB", p->bytes_done / 1e6, g->bytes / 1e6);
    if (ui.steps[1 + BUILD_LINK].state != STEP_WAITING) snprintf(ui.status, sizeof ui.status, "Almost done");
    else if (left > 90) snprintf(ui.status, sizeof ui.status, "About %.0f minutes left. Keep this app open until it is finished.", left / 60);
    else snprintf(ui.status, sizeof ui.status, "About a minute left. Keep this app open until it is finished.");
}

int main(void) {
    static const char *const names[] = {"Read the .nup file", "Read the game's program", "Find its functions", "Write them as C", "Compile the C", "Link the game's code"};
    static Found found[4];
    static Find find = {.title = NAME, .subtitle = "Builds your game on this console. No computer needed.", .by = BY, .folder = FOLDER "/"};
    const char *failed_call = "";
    size_t most = 0;
    int building = 0;
    start = now();
    mkdir(FOLDER, 0777);
    log_file = fopen(FOLDER "/builder.txt", "w");
    if (!freopen(FOLDER "/builder-errors.txt", "w", stderr)) say("no builder-errors.txt");
    for (int i = 0; i < 6; i++) snprintf(ui.steps[ui.step_count++].name, sizeof ui.steps[0].name, "%s", names[i]);
    ui.subtitle = subtitle;
    const int font = draw_begin(APP "/font.raw"), error = screen_open(&failed_call);
    sayf("Mochi Builder 0.2.0; log %s; font %d; screen %s %#x", log_file ? "open" : "NOT open", font, failed_call, (unsigned)error);

    /* Do not exit on our own: close with the PS button > Close Game. */
    for (int frame = 0, tick = 0;; tick++) {
        int draw = tick % 10 == 0;   /* twice a second; the controller is read every time */
        if (!building) {
            if (tick % 40 == 0) {
                static char last[sizeof find.status + 200];
                char text[sizeof last];
                look_everywhere(found, &find);
                advise(found, &find);
                snprintf(text, sizeof text, "%d games known, %d files; %s", game_count, find.game_count, find.status);
                if (strcmp(text, last)) sayf("%s", text), memcpy(last, text, sizeof last);
            }
            const int buttons = pressed(), moved = !!(buttons & DOWN) - !!(buttons & UP);
            if (moved && find.chosen >= 0 && find.chosen + moved >= 0 && find.chosen + moved < find.game_count) {
                find.chosen += moved;
                snprintf(choice, sizeof choice, "%s", found[find.chosen].path);
                draw = 1;
                advise(found, &find);
                sayf("chosen: %s", found[find.chosen].name);
            }
            if (buttons & CROSS && find.chosen >= 0 && found[find.chosen].kind == GAME_READY) {
                pthread_t worker;
                pthread_attr_t attribute;
                chosen = found[find.chosen];
                sayf("building %s out of %s", chosen.name, chosen.path);
                snprintf(subtitle, sizeof subtitle, "Building %s", chosen.name);
                start = now();
                building = 1;
                pthread_attr_init(&attribute);
                pthread_attr_setstacksize(&attribute, 64 << 20);
                if (pthread_create(&worker, &attribute, work, NULL)) {
                    say("the worker could not start");
                    ui.failed = ui.finished = 1;
                    snprintf(ui.status, sizeof ui.status, "The build could not start. Close the app and try again.");
                }
            } else if (draw && !error) ui_draw_find(&find, frame++), screen_show(draw_pixels());
        } else if (draw) {
            const size_t used = mapped();
            if (used > most) most = used;
            BuildProgress p;
            build_progress(&p);
            pthread_mutex_lock(&lock);
            if (!ui.finished) {
                ui.seconds = (int)(now() - start);
                show_progress(&p);
                snprintf(ui.memory, sizeof ui.memory, "Memory %.1f GB", used / GB);
            } else ui.memory[0] = 0;
            const Ui copy = ui;
            pthread_mutex_unlock(&lock);
            if (frame % 60 == 59 && !copy.finished)
                sayf("%.0f%%, functions %ld of %ld, files %ld of %ld, C %.0f of %.0f MB, compiling for %.0f s, %ld pauses, memory now %.2f GB, most %.2f GB", copy.share * 100,
                     p.functions, p.functions_all, p.files_done, p.files, p.bytes_done / 1e6, p.bytes / 1e6, p.compile_seconds, p.pauses, used / GB, most / GB);
            if (!error) ui_draw(&copy, frame), screen_show(draw_pixels());
            frame++;
        }
        sceKernelUsleep(50 * 1000);
    }
}
