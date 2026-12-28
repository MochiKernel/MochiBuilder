"""Build the Builder into work/builder-app/<title ID>: python3 builder/app.py [--pictures FOLDER]
and pack it as work/builder-app/<title ID>.zip

../app/app.py says what is needed. Nothing of a game goes into the app: the games' own apps
bring what it has to know (port.py, recipe).
FOLDER: icon0.png (512 x 512), pic0.dds (3840 x 2160, BC7) and snd0.at9 for the home screen, title/sce_sys if not given. Each may be missing.
"""
import glob
import importlib.util
import os
import shutil
import subprocess
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path[:0] = [HERE, os.path.join(ROOT, "app")]
import port  # noqa: E402
spec = importlib.util.spec_from_file_location("package", os.path.join(ROOT, "app", "app.py"))   # (this file is an app.py too)
package = importlib.util.module_from_spec(spec)
spec.loader.exec_module(package)

args = sys.argv[1:]
pictures = args.pop(args.index("--pictures") + 1) if "--pictures" in args else os.path.join(HERE, "title", "sce_sys")
sources, libraries, flags, local = package.lifter()
sources += [os.path.join(HERE, n) for n in ("main.c", "build.c", "nup.c")] + [
    os.path.join(package.APP, n) for n in ("compiler.cpp", "linker.cpp", "fast_heap.c", "missing.c", "ui.c", "draw.c", "screen.c")]
flags["build.c"] = ["-I" + os.path.join(ROOT, "lifter")]
flags["nup.c"] = ["-I" + os.path.join(os.environ.get("ZSTD") or "/opt/homebrew/opt/zstd", "include")]
libraries += sorted(glob.glob(package.CLANG + "/lib/lib*.a"))
out = package.build("PPSA99436", "Mochi Builder", os.path.join(ROOT, "work", "builder-app"), sources, libraries, icon="M", flags=flags, local=local,
                    content="MOCHIBUILDER0000")
port.lifter(os.path.join(out, "lifter"))
port.version(os.path.join(out, "lifter"))
shutil.rmtree(os.path.join(out, "games"), ignore_errors=True)
shutil.copyfile(os.path.join(HERE, "same-lifters.txt"), os.path.join(out, "same-lifters.txt"))
for name, to in (("icon0.png", "icon0.png"), ("pic0.dds", "pic0.dds"), ("pic0.dds", "pic1.dds"), ("snd0.at9", "snd0.at9")):
    if os.path.exists(os.path.join(pictures, name)):
        shutil.copyfile(os.path.join(pictures, name), os.path.join(out, "sce_sys", to))

with open(out + "/sce_sys/param.json") as new, open(os.path.join(HERE, "title", "sce_sys", "param.json")) as kept:   # (the stores read the copy in the repository)
    assert new.read() == kept.read(), "copy the new param.json to builder/title/sce_sys"

licenses = os.path.join(out, "licenses")
shutil.rmtree(licenses, ignore_errors=True)
os.makedirs(licenses)
for source, to in (("LICENSE", "MochiBuilder.txt"), ("app/font/Montserrat-OFL.txt", "Montserrat.txt"), ("work/ps5-clang/LLVM-LICENSE.TXT", "LLVM.txt"),
                   ("work/ps5-python/PYTHON-LICENSE.TXT", "Python.txt"), ("builder/title/CREDITS.txt", "music.txt")):
    shutil.copyfile(os.path.join(ROOT, source), os.path.join(licenses, to))
shutil.copyfile(os.path.join(package.KIT, "NOTICE.md"), os.path.join(licenses, "ps5-kit.md"))
with open(os.path.join(licenses, "README.txt"), "w") as f:
    f.write("Mochi Builder by MochiKernel, GPL-3.0. Source and credits: https://github.com/MochiKernel/MochiBuilder\n")


def pack(folder, archive):
    """The same input gives the same zip. Nothing of a game, and no folder of this computer, may be in it."""
    files = sorted(os.path.relpath(os.path.join(d, n), folder) for d, _, names in os.walk(folder) for n in names if n != ".DS_Store")
    with zipfile.ZipFile(archive, "w") as z:
        for name in files:
            with open(os.path.join(folder, name), "rb") as f:
                data = f.read()
            if os.path.expanduser("~").encode() in data or name.endswith((".nup", ".nso", "main.npdm")) or "game_code" in name:
                raise SystemExit("STOP: this may not be shared: " + name)
            entry = zipfile.ZipInfo("%s/%s" % (os.path.basename(folder), name), (2026, 1, 1, 0, 0, 0))
            entry.compress_type, entry.external_attr = zipfile.ZIP_DEFLATED, 0o100755 << 16
            z.writestr(entry, data, compresslevel=9)
    print("%s: %d files, %.1f MB" % (archive, len(files), os.path.getsize(archive) / 1e6))


pack(out, out + ".zip")
