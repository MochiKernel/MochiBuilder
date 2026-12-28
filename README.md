<img src="builder/title/sce_sys/icon0.png" width="180" alt="Mochi Builder">

# Mochi Builder

A PS5 app that builds a game from your own dump, on the console, without a computer. It has a lifter, a C compiler and a linker in one app.

This repository has no game files, no game code and no keys.

## Use it

You need a jailbroken PS5 (tested on firmware 13.60 only), your own decrypted `.nup` dump, and the app of a game that supports it. These do:

| App | Game | Time on the PS5 |
|---|---|---|
| [Squid2Recomp](https://github.com/MochiKernel/Squid2Recomp) | Splatoon Raiders 1.1.1 | about 22 minutes |
| [Wild2Recomp](https://github.com/MochiKernel/Wild2Recomp) 0.2.0 or newer | BOTW, NS2 Edition 1.9.0 | about 14 minutes |

1. Download [`PPSA99436.zip`](https://github.com/MochiKernel/MochiBuilder/releases/download/v0.2.0-beta/PPSA99436.zip) ([all releases](https://github.com/MochiKernel/MochiBuilder/releases)), unzip it and copy the folder to `/data/homebrew/` on the PS5. Do the same with the game's app.
2. Copy your `.nup` file to `/data/mochi/`.
3. Open Mochi Builder, choose the game with up and down on the D-pad, and press the cross button. Keep the app open until it is finished.
4. Close it and open the game.

If the app was closed too early, open it and press the cross button again: what was already compiled is kept. `/data/mochi/builder.txt` says what happened, for a bug report. Never share your `.nup` or anything in `/data/mochi/<game>/`: it is made from the game.

A game's app brings its own recipe in a folder `mochi/`, so a new game doesn't need a new Mochi Builder. `builder/port.py` makes that folder.

## Add a game

This is for a project that uses ps5-kit's lifter and has an ordinary build on a computer. `game/split.py` makes the two halves from it: the app without game code (`split`, `app`), and the recipe (`recipe`), then `pack` checks and zips them. `game/game_loader_ps5.c` loads the finished `game_code.so`, and shows what is missing until it is there.

- `builder/games/<folder>/game.txt` says which dump the game needs: title, version, and the SHA-256 of its `main`. `result` is the hash and size of the finished file, once a PS5 made it. `needs` is a file that must be there too.
- A game that changes the lifter's work brings a `game.py` ([Wild2Recomp's](https://github.com/MochiKernel/Wild2Recomp/blob/main/scripts/mochi/game.py) is an example). `before` can patch the lifter, `code` gets each piece of C before it is compiled, `after` runs when all of it was seen, and `files` makes more files from the dump. Such a recipe is `format=2` and needs Mochi Builder 0.2.0 or newer.

## How it works

The whole story, with diagrams and numbers: [Building a game on the console it runs on](docs/how-it-works.md). In short:

- `lifter/` runs ps5-kit's lifter, which turns a game's program into C, in Python inside the app.
- `app/` has the compiler and the linker as functions (`compiler.cpp`, `linker.cpp`), a memory allocator for their threads (`fast_heap.c`) and the screen.
- `builder/` puts them together. `build_run` (`builder/build.h`) makes a game's `game_code.so` out of the program in its `exefs` folder. The lifter hands each piece of C to the compiler's threads as soon as it is written, so the C never goes to the disk. A build that was closed goes on where it was. For Splatoon Raiders the PS5 makes the same file as a Mac ([measurements](app/NOTES.md)). `builder/port.py` collects what it needs for one game, `builder/host_build.sh` makes the same builder for a Mac, and `builder/test_app.py` a test app for the PS5.
- Clang, LLD and Python as libraries for a PS5 app come from [ps5-clang](https://github.com/MochiKernel/ps5-clang).

All measurements: [app/NOTES.md](app/NOTES.md).

## Build the app

You need a Mac with Homebrew's LLVM 18, zstd and ImageMagick, [ps5-kit](https://github.com/Cloudiny/dkb-ps5-recomp) in `~/ps5-kit`, and the two libraries of ps5-clang (`ps5-clang.tar.zst` and `ps5-python.tar.zst`) unpacked in `work/`. Then:

```bash
python3 builder/app.py
```

The result is `work/builder-app/PPSA99436.zip`.

Tests on the computer: `python3 builder/main_test.py`, `python3 builder/nup_test.py` and `lifter/lift_module_test.py`. `lifter/`, `linker/`, `app/` and `builder/` each have a `test_app.py`, which makes an app that compares one step on the PS5 with a computer's result. Those apps hold code made from your game: they are for your own console and must not be shared.

## Credits

- [LLVM](https://llvm.org), Apache License 2.0 with LLVM exceptions
- [dread-ps5](https://github.com/ayanemran/dread-ps5) by ayanemran, GPL-3.0, which first ran Clang and Python inside a PS5 app and showed how to do it
- [Python](https://www.python.org), PSF License 2
- suyu's instruction translator, GPL-2.0-or-later, as ps5-kit has it (used by `lifter/_lift.cpp`, not in this repo)
- [Montserrat](https://github.com/JulietaUla/Montserrat), SIL Open Font License 1.1 (`app/font`)
- The tile's music is [Lofi Chill Vlog Beats](https://pixabay.com/music/lofi-lofi-chill-vlog-beats-573883/) by alex-morgan, Pixabay Content License. It is not covered by this repository's licence
- [ps5-kit](https://github.com/Cloudiny/dkb-ps5-recomp) and [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk), GPL-3.0

License: GPL-3.0, see [LICENSE](LICENSE).
