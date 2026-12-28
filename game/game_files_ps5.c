/* The game's own files, which the title does not have: Mochi Builder made two of them on this console, and the .nup is the user's.
   This finds them before the runtime starts, and says on the screen what is missing if it can't.
   split.py gives what is different for each game: GAME_FOLDER, GAME_NAME, GAME_VERSION_NAME, GAME_TITLE, GAME_VERSION, GAME_MINUTES,
   TITLE_ID, DATA_DIR and ALSO (another folder that may have the .nup file). */
#include "game_loader.h"
#include "draw.h"
#include "nup.h"
#include "screen.h"
#include "ui.h"

#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#ifndef MOCHI
#define MOCHI "/data/mochi"
#endif
#define BUILT MOCHI "/" GAME_FOLDER
#define IMAGE BUILT "/sa/image/image.bin"   /* the game's program as the lifter laid it out: its data comes from here */
#ifndef APP
#define APP "/app0"
#define HOMEBREW "/data/homebrew"
#endif

int sceKernelUsleep(unsigned int microseconds);
int nup_romfs_open(const char *package);      /* the kit's */

/* A game's own part, if it has one: the files that its game.py made are in `files`. 0 if one of them is missing, so the game has to be built. */
__attribute__((weak)) int game_prepare(const char *files) { return (void)files, 1; }

static int is_there(const char *path) {
    struct stat s;
    return !stat(path, &s) && s.st_size > 0;
}
enum { NONE, UNFINISHED, WHOLE };
static int find_nup(const char *folder, char *path, size_t size) {
    int best = NONE;
    DIR *d = opendir(folder);
    if (!d) game_log("%s can't be listed: %d", folder, errno);
    for (struct dirent *e; d && best != WHOLE && (e = readdir(d));) {
        const size_t length = strlen(e->d_name);
        char at[600];
        static Nup nup;
        if (length < 5 || e->d_name[0] == '.' || strcasecmp(e->d_name + length - 4, ".nup")) continue;
        snprintf(at, sizeof at, "%s/%s", folder, e->d_name);
        if (!nup_open(at, &nup)) { game_log("%s is not a .nup file, or can't be read: %d", at, errno); continue; }
        if (nup.have < nup.size) {
            game_log("%s has %llu of %llu bytes", at, (unsigned long long)nup.have, (unsigned long long)nup.size);
            best = UNFINISHED;
            continue;
        }
        if (nup.title != GAME_TITLE || nup.version != GAME_VERSION) { game_log("%s is another game or version", at); continue; }
        snprintf(path, size, "%s", at);
        best = WHOLE;
    }
    if (d) closedir(d);
    return best;
}
/* Mochi Builder reads mochi/ in our app when that is in the usual folder. From elsewhere it can't, so it gets a copy. */
static void copy_folder(const char *from, const char *to) {
    static char data[1 << 16];
    mkdir(to, 0777);
    DIR *d = opendir(from);
    for (struct dirent *e; d && (e = readdir(d));) {
        char a[700], b[700];
        struct stat s;
        if (e->d_name[0] == '.') continue;
        snprintf(a, sizeof a, "%s/%s", from, e->d_name);
        snprintf(b, sizeof b, "%s/%s", to, e->d_name);
        if (stat(a, &s)) continue;
        if (S_ISDIR(s.st_mode)) { copy_folder(a, b); continue; }
        FILE *in = fopen(a, "rb"), *out = fopen(b, "wb");
        size_t n = 0;
        int fine = in && out;
        while (fine && (n = fread(data, 1, sizeof data, in))) fine = fwrite(data, 1, n, out) == n;
        if (in) fclose(in);
        if (out && fclose(out)) fine = 0;
        if (!fine) game_log("%s can't be copied", b);
    }
    if (d) closedir(d);
}
static void tell_builder(void) {
    if (is_there(HOMEBREW "/" TITLE_ID "/mochi/game.txt")) return;
    game_log("a copy of mochi/ for Mochi Builder");
    mkdir(MOCHI, 0777);
    mkdir(MOCHI "/games", 0777);
    copy_folder(APP "/mochi", MOCHI "/games/" GAME_FOLDER);
}
static _Noreturn void show(const Lack *lack) {
    const char *step = "";
    const int font = draw_begin(APP "/font.raw"), error = screen_open(&step);
    game_log("the message: font %d, screen %s %#x", font, step, (unsigned)error);
    if (!error) ui_draw_lack(lack), screen_show(draw_pixels());
    for (;;) sceKernelUsleep(1000 * 1000);   /* (closed with the PS button) */
}

int __real_main(int argc, char **argv);
int __wrap_main(int argc, char **argv) {
    static char nup[600];
    mkdir(DATA_DIR, 0777);
    unlink(DATA_DIR "/loader.log");
    int package = find_nup(MOCHI, nup, sizeof nup);
    if (package != WHOLE) {
        const int other = find_nup(ALSO, nup, sizeof nup);
        if (other > package) package = other;
    }
    const int built = is_there(BUILT "/done.txt") && is_there(BUILT "/game_code.so") && is_there(IMAGE);
    const int code = built && game_prepare(BUILT "/files");
    game_log("package %d %s, built %d, files %d", package, nup, built, code);
    if (!code) tell_builder();
    Lack lack = {.title = GAME_NAME, .subtitle = "Some of the game's files are missing", .by = "by MochiKernel", .file_count = 2,
                 .files = {{"The game's .nup file, version " GAME_VERSION_NAME, package == WHOLE ? "Found" : package ? "Not copied completely" : "Missing", package == WHOLE},
                           {"The game's code, built by Mochi Builder", code ? "Found" : "Not built yet", code}}};
    if (package != WHOLE) lack.advice[0] = code ? "Copy your game's .nup file to " MOCHI "/." : "Copy your .nup file to " MOCHI "/ and build the game with Mochi Builder.";
    else lack.advice[0] = "Open Mochi Builder and build the game. It takes about " GAME_MINUTES " minutes.";
    lack.advice[1] = "Then close this game and open it again.";
    if (package != WHOLE || !code) show(&lack);

    const int wrong = game_load(BUILT "/game_code.so");
    const int files = wrong ? 0 : nup_romfs_open(nup);
    if (wrong || !files) {
        game_log("stopped: code %d, package %d", wrong, files);
        lack.subtitle = "The game can't start";
        if (wrong) lack.files[1].state = "Does not fit this version of the game's app", lack.files[1].fine = 0;
        else lack.files[0].state = "Can't be read", lack.files[0].fine = 0;
        lack.advice[0] = wrong ? "Update Mochi Builder and this app, and build the game again." : "Copy the .nup file again.";
        lack.advice[1] = "The reason is in " DATA_DIR "/loader.log";
        show(&lack);
    }
    setenv("HOS_PS5_NUP", nup, 1);
    chdir("/app0");
    char *own[] = {argc > 0 ? argv[0] : "eboot.bin", IMAGE, "--romfs", "/nup/romfs", argc > 1 ? argv[1] : NULL, NULL};   /* (one argument at most: --restarted) */
    return __real_main(argc > 1 ? 5 : 4, own);
}
