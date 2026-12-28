"""Test nup.c on this computer with .nup files made here: python3 builder/nup_test.py [REAL.nup FOLDER_WITH_ITS_EXEFS]. Needs llvm@18's or the
system's cc, zstd's headers and library, and the zstd command."""
import hashlib
import os
import random
import shutil
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ZSTD = os.environ.get("ZSTD") or "/opt/homebrew/opt/zstd"
MAIN = """
#include "nup.h"
#include <stdio.h>
int main(int n, char **v) {
    Nup nup; char why[300] = "";
    if (!nup_open(v[1], &nup)) return puts("no"), 0;
    if (nup.have < nup.size) return printf("copying %d\\n", nup.count), 0;
    if (!nup.count) return puts("unreadable"), 0;
    const int fine = nup_extract(v[1], &nup, v[2], why, sizeof why);
    printf("%s %016llx %u %d %s\\n", fine ? "fine" : "wrong", (unsigned long long)nup.title, nup.version, nup.count, why);
    return n != 3;
}
"""


def make(path, files, mode="raw", name=None, title=0x0400000000001000, beside=None):
    """Two titles; the older one's program is different. beside: the (id, version) of that one, else the same id and version 0. A folder and a romfs lie beside the program."""
    strings, blob, records, dirs, children = b"", b"", b"", [], []
    blob_at = 1 << 16

    def text(s):
        nonlocal strings
        strings += s.encode()
        return len(strings) - len(s), len(s)

    def add(n, data):
        nonlocal blob, records
        stored = subprocess.run([ZSTD + "/bin/zstd", "-c", "-q"], input=data, capture_output=True, check=True).stdout if mode != "raw" else data
        records += struct.pack("<IIQQQ32sB15x", *text(n), len(data), blob_at + len(blob), len(stored) if mode != "hidden" else len(data),
                               hashlib.sha256(data).digest(), mode == "zstd")
        blob += stored + b"#" * 13
        return len(records) // 80 - 1
    old = [add("main", b"old")]
    new = [add(name or n, d) for n, d in files.items()]
    other = [add("readme.txt", b"x" * 99)]
    # dirs: 0 root of old, 1 its exefs, 2 root of new, 3 its exefs, 4 its romfs, 5 a folder in the exefs
    lists = [[1], [6 + i for i in old], [3, 4], [6 + new[0], 5] + [6 + i for i in new[1:]], [6 + other[0]], []]
    for n, l in zip(("", "exefs", "", "exefs", "romfs", "more"), lists):
        dirs.append(struct.pack("<IIIIQ", *text(n), len(children), len(l), 0))
        children += l
    titles = b"".join(struct.pack("<QIIII40x", i, r, e, m, v) for i, r, e, m, v in (
        (beside[0] if beside else title, 0, 1, 0xffffffff, beside[1] if beside else 0), (title, 2, 3, 4, 65536)))
    tables = titles + b"".join(dirs) + records + struct.pack("<%dI" % len(children), *children)
    toc = struct.pack("<4sIQQQQ8x", b"TOC\1", 2, 6, len(records) // 80, 0x30 + len(tables), len(strings)) + tables + strings
    assert 0x80 + len(toc) < blob_at
    head = struct.pack("<4s60xQ56x", b"NUP\1", blob_at + len(blob))
    with open(path, "wb") as f:
        f.write((head + toc).ljust(blob_at, b"\0") + blob)


def test():
    with tempfile.TemporaryDirectory() as t:
        with open(t + "/t.c", "w") as f:
            f.write(MAIN)
        subprocess.run(["cc", "-std=gnu17", "-O1", "-g", "-fsanitize=address,undefined", "-Wall", "-Wextra", "-I" + HERE, "-I" + ZSTD + "/include", t + "/t.c", HERE + "/nup.c",
                        ZSTD + "/lib/libzstd.a", "-o", t + "/t"], check=True)

        def run(path, folder=t + "/out"):
            r = subprocess.run([t + "/t", path, folder], capture_output=True, text=True)
            assert not r.returncode and not r.stderr, r.stderr
            return r.stdout.strip()
        r = random.Random(1)
        files = {"main": r.randbytes(3 << 20) + b"\0" * (5 << 20), "sdk": bytes(range(256)) * 9000, "rtld": b"r" * 55, "main.npdm": b"n" * 56, "subsdk0": b"s" * 64, "a": b"q" * (1 << 20)}
        for mode in ("raw", "zstd", "hidden"):
            make(t + "/g.nup", files, mode)
            assert run(t + "/g.nup") == "fine 0400000000001000 65536 6", run(t + "/g.nup")
            for n, d in files.items():
                with open(t + "/out/" + n, "rb") as f:
                    assert f.read() == d, (mode, n)
            with open(t + "/g.nup", "rb") as f:
                whole = bytearray(f.read())
            cuts = [0, 3, 100, 200, 700, 1000, 65536, len(whole) - 1]
            for cut in cuts:
                with open(t + "/cut.nup", "wb") as f:
                    f.write(whole[:cut])
                assert run(t + "/cut.nup").split()[0] == ("no" if cut < 128 else "copying"), cut
            whole[65536 + 13 + 3 + 5000] ^= 1
            with open(t + "/bad.nup", "wb") as f:
                f.write(whole)
            assert run(t + "/bad.nup").startswith("wrong"), run(t + "/bad.nup")
            for i in range(60):   # (nothing in the tables may make it read or write where it should not)
                broken = bytearray(whole)
                for _ in range(3):
                    broken[r.randrange(0x80, 0x500)] = r.choice((0, 1, 255, r.randrange(256)))
                with open(t + "/broken.nup", "wb") as f:
                    f.write(broken)
                run(t + "/broken.nup")
                shutil.rmtree(t + "/out", ignore_errors=True)   # (broken names are new files each time)
        for beside in ((0x0100000000001000, 65536), (0x0100000000001000, 1 << 20)):   # a Switch 2 Edition lies beside the Switch 1 game
            make(t + "/g.nup", files, beside=beside)
            assert run(t + "/g.nup") == "fine 0400000000001000 65536 6", run(t + "/g.nup")
        for name in ("../x", "a/b", ".hidden", "x" * 64):
            make(t + "/g.nup", files, name=name)
            assert run(t + "/g.nup") == "unreadable", name
        print("made files: fine")
        if len(sys.argv) > 2:
            print(run(sys.argv[1]))
            for n in sorted(x for x in os.listdir(sys.argv[2]) if x[0] != "."):
                with open(os.path.join(sys.argv[2], n), "rb") as a, open(t + "/out/" + n, "rb") as b:
                    assert a.read() == b.read(), n
                print("the same:", n)


if __name__ == "__main__":
    test()
