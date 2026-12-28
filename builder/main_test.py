"""Test on this computer how the Builder finds games and .nup files: python3 builder/main_test.py. Needs what nup_test.py needs."""
import hashlib
import os
import shutil
import subprocess
import tempfile
import time

import nup_test

HERE, ZSTD = nup_test.HERE, nup_test.ZSTD
APP = os.path.join(os.path.dirname(HERE), "app")
FILES = {"main": b"m" * 5000, "sdk": b"s" * 5000}
RESULT = b"the result"


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(text if isinstance(text, bytes) else text.encode())


with tempfile.TemporaryDirectory() as t:
    data, homebrew = t + "/mochi", t + "/homebrew"
    write(t + "/app/lifter/version.txt", "lifter1\n")
    write(t + "/built", RESULT)
    write(t + "/hash.c", '#include "hash_file.h"\nint main(int n, char **v) { uint64_t s, h = hash_file(v[n - 1], &s); printf("%016llx %llu", (unsigned long long)h, (unsigned long long)s); }')
    subprocess.run(["cc", "-iquote", APP, t + "/hash.c", "-o", t + "/hash"], check=True)
    result = subprocess.run([t + "/hash", t + "/built"], capture_output=True, text=True, check=True).stdout
    subprocess.run(["cc", "-std=gnu17", "-O1", "-g", "-fsanitize=address,undefined", "-Wall", "-Wextra", '-DFOLDER="%s"' % data, '-DAPP="%s/app"' % t,
                    '-DHOMEBREW="%s"' % homebrew, '-DTEST="%s"' % t, "-iquote", APP, "-iquote", HERE, "-I" + ZSTD + "/include", HERE + "/main.c", HERE + "/main_test.c",
                    HERE + "/nup.c", APP + "/ui.c", APP + "/draw.c", ZSTD + "/lib/libzstd.a", "-o", t + "/builder"], check=True)

    def recipe(at, **more):
        g = dict(format=1, folder="a-game", name="A Game", version_name="1.1", title="0400000000001000", version=65536, also=t + "/other",
                 main=hashlib.sha256(FILES["main"]).hexdigest(), result=result, time="69 1180 1497000000", pace="0 " * 20 + "1", lifter="lifter1")
        g.update(more)
        write(at + "/game.txt", "".join("%s=%s\n" % i for i in g.items()))
        write(at + "/port/args.txt", "-O1\n")
        write(at + "/port/version.txt", "port1\n")

    def case(name, setup, *wanted, press=False, keep=False, moves=()):
        if not keep:
            for d in (data, homebrew, t + "/other"):
                shutil.rmtree(d, ignore_errors=True)
                os.makedirs(d)
        setup()
        with open(t + "/log", "w") as log:
            p = subprocess.Popen([t + "/builder"], stdout=log, stderr=log)
            end, text = time.time() + 15, ""
            for move, then in moves:
                while time.time() < end and "Press X" not in text:
                    time.sleep(.05)
                    text = open(t + "/log").read()
                write(t + "/" + move, "")
                while time.time() < end and then not in open(t + "/log").read():
                    time.sleep(.05)
                assert then in open(t + "/log").read(), (name, move, then, open(t + "/log").read())
            while time.time() < end and not all(w in text for w in wanted):
                time.sleep(.1)
                assert p.poll() is None, open(t + "/log").read() + open(data + "/builder-errors.txt").read()
                text = open(t + "/log").read()
                if press and "Press X" in text:
                    write(t + "/x", "")
            p.kill()
            p.wait()
        if os.path.exists(t + "/x"):
            os.remove(t + "/x")
        assert all(w in text for w in wanted), "%s: wanted %s\n%s" % (name, wanted, text)
        errors = open(data + "/builder-errors.txt").read()
        assert not errors, errors
        print("fine:", name)
        return text
    nup = lambda folder=data: nup_test.make(folder + "/whatever.nup", FILES)
    both = lambda: (recipe(homebrew + "/PPSA1/mochi"), nup())
    case("nothing there", lambda: None, "0 games known, 0 files; Waiting for a .nup file")
    case("no app for the game", nup, "0 games known, 1 files; This file can't be built here")
    case("the app brings the recipe", both, "1 games known, 1 files; Press X to build A Game")
    case("a copy of the recipe", lambda: (recipe(data + "/games/a-game"), nup()), "1 games known, 1 files; Press X")
    case("both, once", lambda: (both(), recipe(data + "/games/a-game")), "1 games known, 1 files; Press X")
    case("the .nup in the other folder", lambda: (recipe(homebrew + "/PPSA1/mochi"), nup(t + "/other")), "1 files; Press X")
    case("the .nup in both folders, once", lambda: (both(), nup(t + "/other")), "1 files; Press X")
    case("another version", lambda: (recipe(homebrew + "/PPSA1/mochi", version=1), nup()), "1 games known, 1 files; This file can't be built here")
    case("a recipe of format 2", lambda: (recipe(homebrew + "/PPSA1/mochi", format=2), nup()), "1 games known, 1 files; Press X")
    case("a recipe for a newer Builder", lambda: (recipe(homebrew + "/PPSA1/mochi", format=3), nup()), "1 games known, 1 files; This file can't be built here")
    case("a bad folder name", lambda: (recipe(homebrew + "/PPSA1/mochi", folder="../x"), nup()), "0 games known, 1 files; This file can't be built here")
    def three():
        for i, n in enumerate(("Zed", "Alpha", "Middle")):
            files = {"main": n.encode() * 1000, "sdk": b"s" * 5000}
            nup_test.make("%s/%d.nup" % (data, i), files, title=0x1000 + i)
            recipe(homebrew + "/PPSA%d/mochi" % i, folder=n.lower(), name=n, title="%016x" % (0x1000 + i), main=hashlib.sha256(files["main"]).hexdigest())
    case("three games, the first by name", three, "3 games known, 3 files; Press X to build Alpha")
    text = case("down, down, up, X", three, "finished after", press=True, moves=(("down", "chosen: Middle"), ("down", "chosen: Zed"), ("up", "chosen: Middle")))
    assert "building Middle" in text and os.listdir(data).count("middle") == 1 and "alpha" not in os.listdir(data)
    case("the built one comes last", lambda: None, "Press X to build Alpha", keep=True, moves=(("down", "chosen: Zed"), ("down", "chosen: Middle")))
    text = case("the build", both, "finished after", press=True)
    assert homebrew + "/PPSA1/mochi/port" in text and open(data + "/a-game/game_code.so", "rb").read() == RESULT and not os.path.exists(data + "/a-game/exefs")
    case("built already", lambda: None, "1 files; Close this app and open the game", keep=True)
    case("a new lifter does not make it old", lambda: write(t + "/app/lifter/version.txt", "lifter2\n"), "1 files; Close this app", keep=True)
    case("a new recipe does", lambda: write(homebrew + "/PPSA1/mochi/port/version.txt", "port2\n"), "1 files; Press X", keep=True)
    case("with a new lifter the result is not compared", lambda: write(t + "/built", "something else"), "not compared", "finished after", press=True, keep=True)
    write(t + "/app/same-lifters.txt", "lifter0 a note\nlifter1 a note\n")
    case("with one that is known to do the same it is", both, "FAILED after", press=True)
    os.remove(t + "/app/same-lifters.txt")
    write(t + "/app/lifter/version.txt", "lifter1\n")
    case("a game whose result is not known", lambda: (recipe(homebrew + "/PPSA1/mochi", result=""), nup()), "not compared", "finished after", press=True)
    case("a file it needs is missing", lambda: recipe(homebrew + "/PPSA1/mochi", needs="files/x"), "1 files; Press X", keep=True)
    case("and is there", lambda: write(data + "/a-game/files/x", "x"), "1 files; Close this app", keep=True)
    case("a wrong result", both, "FAILED after", press=True)
    assert not os.path.exists(data + "/a-game/done.txt")
