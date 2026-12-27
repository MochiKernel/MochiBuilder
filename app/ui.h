#pragma once
/* What the screen shows while something is built. */
typedef struct {
    const char *title, *subtitle, *by;   /* by: who made the app, or NULL */
    struct { char name[64], result[96]; enum { STEP_WAITING, STEP_RUNNING, STEP_DONE, STEP_FAILED } state; } steps[8];
    int step_count;
    char status[128], memory[96];
    double share;       /* of the whole work that is done, 0 to 1 */
    int seconds;        /* since the start */
    int failed, finished;
} Ui;
void ui_draw(const Ui *ui, int frame);

/* The screen before that: what to copy where, and the games that are there. */
typedef struct {
    const char *title, *subtitle, *by, *folder;
    struct { char name[96], state[96]; enum { GAME_READY, GAME_BUSY, GAME_BUILT, GAME_REFUSED } kind; } games[4];
    int game_count, chosen;   /* chosen: one of games, or -1 */
    char status[160];
} Find;
void ui_draw_find(const Find *find, int frame);

/* A game that lacks some of its files: which ones, and what to do. */
typedef struct {
    const char *title, *subtitle, *by, *advice[2];
    struct { const char *name, *state; int fine; } files[4];
    int file_count;
} Lack;
void ui_draw_lack(const Lack *lack);
