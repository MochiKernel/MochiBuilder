#include "ui.h"
#include "draw.h"
#include "screen.h"

#include <stdio.h>
#include <string.h>

#define WHITE RGB(255, 255, 255)
#define SOFT RGB(170, 188, 206)
#define DIM RGB(96, 116, 136)
#define PANEL RGB(20, 42, 62)
#define GOLD RGB(240, 180, 69)
#define GREEN RGB(72, 190, 130)
#define RED RGB(226, 92, 84)
enum { LEFT = 120, RIGHT = SCREEN_WIDTH - 120, LIST_TOP = 300, ROW = 74 };

static void right_text(int right, int baseline, int size, uint32_t color, const char *text) {
    draw_text(right - draw_text_width(size, text), baseline, size, color, text);
}

static void head(const char *title, const char *subtitle, const char *by) {
    draw_clear(RGB(10, 26, 42), RGB(5, 12, 20));
    draw_text(LEFT, 160, TEXT_LARGE, WHITE, title);
    draw_text(LEFT, 222, TEXT_NORMAL, SOFT, subtitle);
    if (by) right_text(RIGHT, 222, TEXT_NORMAL, SOFT, by);
}

void ui_draw(const Ui *ui, int frame) {
    char text[64];
    head(ui->title, ui->subtitle, ui->by);
    snprintf(text, sizeof text, "%d:%02d", ui->seconds / 60, ui->seconds % 60);
    right_text(RIGHT, 160, TEXT_LARGE, GOLD, text);

    for (int i = 0; i < ui->step_count; i++) {
        const int y = LIST_TOP + i * ROW, state = ui->steps[i].state;
        const uint32_t mark = state == STEP_DONE ? GREEN : state == STEP_FAILED ? RED : state == STEP_RUNNING ? GOLD : DIM;
        const int beat = frame % 4 < 2 ? 4 : 0;
        draw_box(LEFT, y, RIGHT - LEFT, ROW - 10, 16, PANEL, state == STEP_RUNNING ? 255 : 150);
        if (state == STEP_RUNNING) draw_box(LEFT + 26 - beat / 2, y + 23 - beat / 2, 18 + beat, 18 + beat, 11, mark, 255);
        else draw_box(LEFT + 26, y + 23, 18, 18, 9, mark, 255);
        draw_text(LEFT + 70, y + 44, TEXT_NORMAL, state == STEP_WAITING ? DIM : WHITE, ui->steps[i].name);
        right_text(RIGHT - 28, y + 44, TEXT_NORMAL, state == STEP_FAILED ? RED : SOFT, ui->steps[i].result);
    }

    const int full = RIGHT - LEFT, done = (int)(full * (ui->share < 0 ? 0 : ui->share > 1 ? 1 : ui->share));
    draw_box(LEFT, 926, full, 22, 11, PANEL, 255);
    if (done > 22) draw_box(LEFT, 926, done, 22, 11, ui->failed ? RED : ui->finished ? GREEN : GOLD, 255);
    draw_text(LEFT, 1000, TEXT_SMALL, ui->failed ? RED : WHITE, ui->status);
    right_text(RIGHT, 1000, TEXT_SMALL, SOFT, ui->memory);
}

void ui_draw_find(const Find *find, int frame) {
    enum { CARD = 96, FIRST = 330 };
    const int row = find->game_count > 3 ? 72 : CARD, pitch = row + 12, middle = row / 2;
    const uint32_t dot = frame % 4 < 2 ? GOLD : DIM;
    head(find->title, find->subtitle, find->by);
    draw_text(LEFT, 316, TEXT_NORMAL, WHITE, "Copy your game's .nup file to this folder:");
    draw_box(LEFT, FIRST + 14, RIGHT - LEFT, CARD, 16, PANEL, 255);
    draw_text(LEFT + 32, FIRST + 74, TEXT_NORMAL, GOLD, find->folder);
    draw_text(LEFT, 494, TEXT_SMALL, SOFT, "Use FTP or a file manager. You can leave this app open: the file shows up here by itself.");

    draw_text(LEFT, 588, TEXT_NORMAL, WHITE, "Games found");
    if (find->game_count > 1) right_text(RIGHT, 588, TEXT_SMALL, SOFT, "Choose with up and down");
    if (!find->game_count) {
        draw_box(LEFT, 616, RIGHT - LEFT, CARD, 16, PANEL, 150);
        draw_box(LEFT + 32, 655, 18, 18, 9, dot, 255);
        draw_text(LEFT + 76, 675, TEXT_NORMAL, DIM, "Nothing yet, still looking");
    }
    for (int i = 0; i < find->game_count; i++) {
        const int y = 616 + i * pitch, kind = find->games[i].kind, chosen = i == find->chosen && find->game_count > 1;
        const uint32_t mark = kind == GAME_READY || kind == GAME_BUILT ? GREEN : kind == GAME_BUSY ? dot : RED;
        if (chosen) draw_box(LEFT - 5, y - 5, RIGHT - LEFT + 10, row + 10, 20, GOLD, 255), draw_box(LEFT, y, RIGHT - LEFT, row, 16, PANEL, 255);
        else draw_box(LEFT, y, RIGHT - LEFT, row, 16, PANEL, kind == GAME_READY ? 255 : 150);
        draw_box(LEFT + 32, y + middle - 9, 18, 18, 9, mark, 255);
        draw_text(LEFT + 76, y + middle + 11, TEXT_NORMAL, WHITE, find->games[i].name);
        right_text(RIGHT - 32, y + middle + 11, TEXT_NORMAL, kind == GAME_REFUSED ? RED : SOFT, find->games[i].state);
    }
    draw_text(LEFT, 1000, TEXT_NORMAL, WHITE, find->status);
}

void ui_draw_lack(const Lack *lack) {
    head(lack->title, lack->subtitle, lack->by);
    for (int i = 0; i < lack->file_count; i++) {
        const int y = LIST_TOP + i * 108, fine = lack->files[i].fine;
        draw_box(LEFT, y, RIGHT - LEFT, 96, 16, PANEL, fine ? 150 : 255);
        draw_box(LEFT + 32, y + 39, 18, 18, 9, fine ? GREEN : RED, 255);
        draw_text(LEFT + 76, y + 59, TEXT_NORMAL, WHITE, lack->files[i].name);
        right_text(RIGHT - 32, y + 59, TEXT_NORMAL, fine ? SOFT : RED, lack->files[i].state);
    }
    for (int i = 0; i < 2; i++) if (lack->advice[i]) draw_text(LEFT, 944 + i * 56, TEXT_NORMAL, WHITE, lack->advice[i]);
}
