/* The screens as raw pictures, to look at them on a computer: preview FONT OUT. SPDX-License-Identifier: GPL-3.0-or-later */
#include "draw.h"
#include "screen.h"
#include "ui.h"
#include <stdio.h>

static void save(const char *folder, const char *name) {
    char path[600];
    snprintf(path, sizeof path, "%s/%s.rgba", folder, name);
    FILE *f = fopen(path, "wb");
    if (f) fwrite(draw_pixels(), 4, SCREEN_WIDTH * SCREEN_HEIGHT, f), fclose(f);
}
int main(int count, char **v) {
    if (count != 3 || !draw_begin(v[1])) return 1;
    Find find = {.title = "Builder", .subtitle = "Builds your game on this console. No computer needed.", .by = "by MochiKernel", .folder = "/data/mochi/",
                 .status = "Waiting for a .nup file"};
    ui_draw_find(&find, 0), save(v[2], "1-waiting");
    find.game_count = 1, find.chosen = 0;
    snprintf(find.games[0].name, sizeof find.games[0].name, "Splatoon Raiders 1.1.1");
    snprintf(find.games[0].state, sizeof find.games[0].state, "Copying, 43%%");
    find.games[0].kind = GAME_BUSY;
    snprintf(find.status, sizeof find.status, "Wait until the file is copied");
    ui_draw_find(&find, 0), save(v[2], "2-copying");
    snprintf(find.games[0].state, sizeof find.games[0].state, "Ready to build");
    find.games[0].kind = GAME_READY;
    snprintf(find.status, sizeof find.status, "Press X to build. It takes about 22 minutes.");
    ui_draw_find(&find, 0), save(v[2], "3-ready");
    Ui ui = {.title = "Builder", .subtitle = "Building Splatoon Raiders 1.1.1", .by = "by MochiKernel", .step_count = 6, .share = 0.55, .seconds = 723,
             .status = "About 10 minutes left. Keep this app open until it is finished.", .memory = "Memory 8.4 GB"};
    static const char *const text[][2] = {{"Read the .nup file", "1 s"}, {"Read the game's program", "7 s"}, {"Find its functions", "62 s"},
        {"Write them as C", "171520 of 268363 functions"}, {"Compile the C", "530 of about 1470 MB"}, {"Link the game's code", ""}};
    for (int i = 0; i < 6; i++) {
        snprintf(ui.steps[i].name, sizeof ui.steps[i].name, "%s", text[i][0]);
        snprintf(ui.steps[i].result, sizeof ui.steps[i].result, "%s", text[i][1]);
        ui.steps[i].state = i < 3 ? STEP_DONE : i < 5 ? STEP_RUNNING : STEP_WAITING;
    }
    ui_draw(&ui, 0), save(v[2], "4-building");
    for (int i = 0; i < 6; i++) ui.steps[i].state = STEP_DONE;
    snprintf(ui.steps[3].result, sizeof ui.steps[3].result, "268363 functions");
    snprintf(ui.steps[4].result, sizeof ui.steps[4].result, "19:40");
    snprintf(ui.steps[5].result, sizeof ui.steps[5].result, "6 s");
    snprintf(ui.status, sizeof ui.status, "Finished. Close this app and open the game.");
    ui.subtitle = "Splatoon Raiders 1.1.1 is ready";
    ui.memory[0] = 0, ui.finished = 1, ui.share = 1, ui.seconds = 1298;
    ui_draw(&ui, 0), save(v[2], "5-finished");
    return 0;
}
