"""split.py : takes a ps5-kit project's finished build apart: a runtime without any game code, and what Mochi Builder needs to make the
game's code on the PS5. A project's own script calls split(), adds its files to the app and calls pack().

This needs a finished build on this computer, because the names that connect the two parts are read from its objects. What is made on the
way stays in the folder `out`. One file there, game_code.so, is made from the game: it is only linked to learn its names, and deleted
again. SPDX-License-Identifier: GPL-3.0-or-later
"""
import concurrent.futures
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
BUILDER = os.path.dirname(HERE)
KIT = os.path.join(os.environ.get("PS5_KIT") or os.path.expanduser("~/ps5-kit"), "kit")
LLVM = os.environ.get("LLVM_BIN") or next(d for d in ("/opt/homebrew/opt/llvm@18/bin", "/usr/lib/llvm-18/bin") if os.path.isdir(d))
ZSTD = os.environ.get("ZSTD") or "/opt/homebrew/opt/zstd"
tool = lambda name: os.path.join(LLVM, name)


def run(*command):
    r = subprocess.run(command, capture_output=True, text=True)
    if r.returncode:
        sys.exit("STOP: %s\n%s" % (" ".join(command)[:200], (r.stdout + r.stderr)[-4000:]))
    return r.stdout


def names(path):
    given, wanted = set(), set()
    for line in run(tool("llvm-nm"), path).splitlines():
        part = line.split()
        if len(part) >= 2 and len(part[-2]) == 1:
            (wanted if part[-2] in "Uwv" else given if part[-2].isupper() else set()).add(part[-1])
    return given, wanted


def read_game(folder):
    """builder/games/<folder>/game.txt"""
    with open(os.path.join(BUILDER, "builder", "games", folder, "game.txt")) as f:
        return dict(line.rstrip("\n").split("=", 1) for line in f) | {"folder": folder}


def defines(game, title_id, data):
    """What game_files_ps5.c has to know"""
    begin, compile_, _ = map(float, game["time"].split())
    text = lambda s: '"%s"' % s
    return [("GAME_FOLDER", text(game["folder"])), ("GAME_NAME", text(game["name"])), ("GAME_VERSION_NAME", text(game["version_name"])),
            ("GAME_TITLE", "0x%sull" % game["title"]), ("GAME_VERSION", game["version"]), ("GAME_MINUTES", text("%.0f" % ((begin + compile_) / 60 + 1))),
            ("ALSO", text(game["also"])), ("TITLE_ID", text(title_id)), ("DATA_DIR", text(data))]


def split(work, out, folder, title_id, data, change=None, instead=None, more=()):
    """The runtime as out/runtime.elf. work: the project's build (link, obj, rt64, lift); folder: the game's in builder/games; data: the app's
    folder on the PS5; change: {the kit's compiler option for the game: the project's}; instead: {an object of the link: another one};
    more: sources of the project for the loader (game_prepare)."""
    os.makedirs(out, exist_ok=True)
    instead, game_txt = instead or {}, read_game(folder)
    at = lambda name: os.path.join(out, name)

    def response(name, arguments):
        with open(at(name), "w") as f:
            f.writelines('"%s"\n' % a.replace("\\", "\\\\").replace('"', '\\"') for a in arguments)
        return "@" + at(name)

    with open(os.path.join(KIT, "kit.json")) as f:
        info = json.load(f)
    place = lambda a: a.replace("{kit}", KIT).replace("{rt64}", os.path.join(work, "rt64")).replace("{gen}", os.path.join(work, "lift", "sa", "gen"))
    target = [place(a) for a in info["target_flags"]]
    game_flags = target + [place((change or {}).get(a, a)) for a in info["game_flags"]]

    # ---- 1. The finished link, taken apart: the game's objects and the runtime's
    with open(os.path.join(work, "link", "link.rsp")) as f:
        link = [line.rstrip("\n")[1:-1] for line in f]
    of_game = lambda a: a.startswith(os.path.join(work, "obj") + os.sep)
    game = [a for a in link if of_game(a)]
    host = [instead.get(a, a) for a in link if a.endswith(".o") and not of_game(a)]
    wraps = [a for a in link if a.startswith("--wrap=f_")]


    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        in_game, in_host = list(pool.map(names, game)), list(pool.map(names, host))
    game_has = set().union(*(g for g, _ in in_game))
    host_has, host_wants = (set().union(*(n[i] for n in in_host)) for i in (0, 1))
    host_wants |= {n[7:] for n in host_wants if n.startswith("__real_")}
    to_host = sorted((host_wants & game_has) - host_has - {"a64_dirty"})
    weak = sorted((game_has & host_has) - set(to_host))   # weak in the game's a64_rt.c: the runtime's own win

    # ---- 2. What Mochi Builder needs: a64_rt.c without the page marks, which are in the runtime, and how to link game_code.so
    with open(os.path.join(work, "rt64", "a64_rt.c")) as f:
        text, count = re.subn(r"^uint8_t a64_dirty\[A64_DIRTY_PAGES\];.*$", "", f.read(), flags=re.M)
    if count != 1:
        sys.exit("STOP: a64_rt.c is not as it was")
    with open(at("a64_rt.c"), "w") as f:
        f.write(text)
    run(tool("clang"), *game_flags, "-c", at("a64_rt.c"), "-o", at("a64_rt.o"))
    game = sorted(at("a64_rt.o") if os.path.basename(a) == "game_a64_rt.o" else a for a in game)
    with open(at("game.map"), "w") as f:
        f.write("{\n    global:\n%s    local: *;\n};\n" % "".join("        %s;\n" % n for n in to_host + weak))
    run(tool("ld.lld"), response("game.rsp", [
        "-m", "elf_x86_64", "-shared", "-z", "max-page-size=0x4000", "-z", "norelro", "-T", os.path.join(HERE, "game.ld"),
        "--version-script", at("game.map"), "--hash-style=sysv", "--gc-sections", "--strip-debug", "--build-id=none", "-z", "undefs"] + wraps +
        ["-o", at("game_code.so")] + game))
    from_host = sorted({line.split()[-1] for line in run(tool("llvm-nm"), "-D", "--undefined-only", at("game_code.so")).splitlines()} | set(weak))
    os.remove(at("game_code.so"))
    print("the game takes %d names from the runtime and gives %d" % (len(from_host), len(to_host)))

    # ---- 3. The table that connects them
    function, size = {}, {}
    for path in game:
        if re.search(r"hos_image|a64_rt", path):
            for line in run(tool("llvm-readelf"), "-sW", path).splitlines():
                part = line.split()
                if len(part) == 8 and part[7] in to_host:
                    function[part[7]], size[part[7]] = part[3] == "FUNC", int(part[2], 0)
    function.update({n: True for n in to_host if n.startswith("f_")})
    if set(function) != set(to_host):
        sys.exit("STOP: what are %s?" % sorted(set(to_host) - set(function)))
    room = {n: max(size.get(n, 0), 256 if n in ("hos_module_init", "hos_module_name", "hos_main_build_id") else 8) for n in to_host}
    with open(at("link_table.s"), "w") as f:
        w = f.write
        w('.section .rodata.names,"a",@progbits\n')
        for i, n in enumerate(from_host):
            w('.Le%d: .asciz "%s"\n' % (i, n))
        for i, n in enumerate(to_host):
            w('.Li%d: .asciz "%s"\n' % (i, n))
        w('.section .data.rel.ro.game,"aw",@progbits\n.balign 16\n.globl game_exports\ngame_exports:\n')
        for i, n in enumerate(from_host):
            w("    .quad .Le%d, %s\n" % (i, n))
        w(".globl game_imports\ngame_imports:\n")
        for i, n in enumerate(to_host):
            w("    .quad .Li%d, %s\n    .long %d, %d\n" % (i, "slot_" + n if function[n] else n, 8 if function[n] else room[n], function[n]))
        w('.section .rodata.counts,"a",@progbits\n.balign 4\n.globl game_export_count\ngame_export_count: .long %d\n' % len(from_host))
        w(".globl game_import_count\ngame_import_count: .long %d\n" % len(to_host))
        for n in to_host:
            if function[n]:
                w('.section .bss.slot_%s,"aw",@nobits\n.balign 8\nslot_%s: .zero 8\n' % (n, n))
                w('.section .text.%s,"ax",@progbits\n.balign 16\n.globl %s\n.type %s,@function\n%s: jmpq *slot_%s(%%rip)\n' % ((n,) * 5))
            else:
                w('.section .bss.%s,"aw",@nobits\n.balign 16\n.globl %s\n.type %s,@object\n%s: .zero %d\n' % (n, n, n, n, room[n]))
        w('.section .bss.a64_dirty,"aw",@nobits\n.balign 64\n.globl a64_dirty\n.type a64_dirty,@object\na64_dirty: .zero %d\n' % (1 << 27))
    run(tool("clang"), "-target", "x86_64-sie-ps5", "-c", at("link_table.s"), "-o", at("link_table.o"))

    # ---- 4. The runtime with the loader
    objects = [at("link_table.o")]
    ours = [os.path.join(HERE, n) for n in ("game_loader.c", "game_loader_ps5.c", "game_files_ps5.c")] + list(more)
    theirs = [os.path.join(BUILDER, *n) for n in (("builder", "nup.c"), ("app", "ui.c"), ("app", "draw.c"), ("app", "screen.c"))]
    for source in ours + theirs:
        objects.append(at(os.path.basename(source)[:-2] + ".o"))
        run(tool("clang"), *target, "-march=znver2", "-O2", "-Wall", "-Wextra", "-Werror", "-ffunction-sections", "-fdata-sections",
            *["-D%s=%s" % d for d in defines(game_txt, title_id, data)], "-iquote", HERE, "-iquote", os.path.join(BUILDER, "app"), "-iquote", os.path.join(BUILDER, "builder"),
            "-I", os.path.join(ZSTD, "include"), "-c", source, "-o", objects[-1])
    new = [a for a in link if not of_game(a) and not a.startswith(("-Map=", "--wrap=f_"))]
    new[new.index("-o") + 1] = at("runtime.elf")
    new = [instead.get(a, a) for a in new]
    first = next(i for i, a in enumerate(new) if a.endswith(".a"))
    run(tool("ld.lld"), response("runtime.rsp", ["--wrap=main", "--strip-debug"] + wraps + new[:first] + objects + new[first:]))
    with open(os.path.join(KIT, "link", "exported.txt")) as f:
        exported = set(f.read().split())
    missing = {line.split()[-1].split("@")[0] for line in run(tool("llvm-nm"), "-D", "--undefined-only", at("runtime.elf")).splitlines()} - exported
    if missing:
        sys.exit("STOP: no module of the PS5 has " + " ".join(sorted(missing)[:30]))


def app(out, folder, native):
    """The app's folder: the kit's title, the runtime as eboot.bin, the font of the messages and the licences"""
    shutil.rmtree(folder, ignore_errors=True)
    shutil.copytree(os.path.join(KIT, "title"), folder, ignore=shutil.ignore_patterns(".*"))
    elf, middle = os.path.join(out, "runtime.elf"), os.path.join(out, "eboot.elf")
    run(native, "link", "--in", elf, "--out", middle, "--stub-dir", os.path.join(KIT, "sdk", "target", "lib"),
        "--stub", os.path.join(KIT, "lib", "stubs", "libSceAgc.so"), "--stub", os.path.join(KIT, "lib", "stubs", "libSceAgcDriver.so"),
        "--module-sdk", "0x02000009", "--companion-sdk", "0x08050001", "--file-name", "eboot.elf")
    run(native, "self", "--sign", "--in", middle, "--out", os.path.join(folder, "eboot.bin"), "--magic", "0x1D3D154F")
    os.remove(middle)
    run(sys.executable, os.path.join(BUILDER, "app", "font.py"), os.path.join(folder, "font.raw"))
    shutil.copyfile(os.path.join(BUILDER, "app", "font", "Montserrat-OFL.txt"), os.path.join(folder, "font.raw-LICENSE.txt"))
    shutil.copyfile(os.path.join(KIT, "NOTICE.md"), os.path.join(folder, "NOTICE-ps5-kit.md"))


def recipe(project, out, folder, app_folder, files=(), change=None):
    """mochi/ in the app: what Mochi Builder needs. files: game.py and what it imports."""
    sys.path.insert(0, os.path.join(BUILDER, "builder"))
    import port
    port.recipe(folder, project, out, os.path.join(app_folder, "mochi"), files, change)


def pack(app_folder, never=()):
    """app_folder.zip. Nothing of the game may be in it (never: bytes that only the game's data has), and the same input gives the same zip."""
    files = sorted(os.path.relpath(os.path.join(d, n), app_folder) for d, _, found in os.walk(app_folder) for n in found)
    if any(re.search(r"\.nup$|game_code|image\.bin|\.o$|/code_\d", n) for n in files) or os.path.getsize(os.path.join(app_folder, "eboot.bin")) > 60 << 20:
        sys.exit("STOP: something of the game is in the app")
    archive = app_folder + ".zip"
    with zipfile.ZipFile(archive, "w") as z:
        for name in files:
            entry = zipfile.ZipInfo("%s/%s" % (os.path.basename(app_folder), name), (2026, 1, 1, 0, 0, 0))
            entry.compress_type, entry.external_attr = zipfile.ZIP_DEFLATED, 0o100755 << 16
            with open(os.path.join(app_folder, name), "rb") as f:
                data = f.read()
            if os.path.expanduser("~").encode() in data:
                sys.exit("STOP: a folder of this computer is in " + name)
            if any(n in data for n in never):
                sys.exit("STOP: the game's data is in " + name)
            z.writestr(entry, data, compresslevel=9)
    with open(archive, "rb") as f:
        print("%s: %d files, %.1f MB, SHA-256 %s" % (archive, len(files), os.path.getsize(archive) / 1e6, hashlib.sha256(f.read()).hexdigest()))
