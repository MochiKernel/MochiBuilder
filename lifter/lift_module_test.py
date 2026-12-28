"""Test _lift.cpp's two unpackers on this computer: python3.12 -I lifter/lift_module_test.py FOLDER_WITH_LIFT_SO. Needs the zstd command."""
import random
import subprocess
import sys

sys.path.insert(0, sys.argv[1])
import _lift  # noqa: E402

r = random.Random(1)


def yaz0(data):
    """Random matches wherever they fit, so that every form comes up"""
    out, at = bytearray(b"Yaz0" + len(data).to_bytes(4, "big") + bytes(8)), 0
    while at < len(data):
        code_at, code = len(out), 0
        out.append(0)
        for bit in range(8):
            if at >= len(data):
                break
            back = r.choice((1, 2, 3, r.randrange(1, 0x1001)))
            most = r.choice((3, 17, 18, 0x111))
            n = 0
            while back <= at and n < most and at + n < len(data) and data[at + n] == data[at + n - back]:
                n += 1
            if n < 3:
                code |= 0x80 >> bit
                out.append(data[at])
                at += 1
                continue
            out += bytes((((n - 2) << 4 if n < 18 else 0) | (back - 1) >> 8, (back - 1) & 255)) + (bytes((n - 18,)) if n >= 18 else b"")
            at += n
        out[code_at] = code
    return bytes(out)


def refused(function, *args):
    try:
        function(*args)
    except ValueError:
        return True
    return False


for size in (0, 1, 7, 8, 9, 300, 70000):
    data = b"".join(r.choice((b"abc", b"a" * r.randrange(400), r.randbytes(3))) for _ in range(size))[:size]
    packed = yaz0(data)
    assert _lift.unyaz0(packed) == data and _lift.unyaz0(packed + b"more") == data, size
    if size > 8:
        assert all(refused(_lift.unyaz0, packed[:n]) for n in (0, 3, 15, 16, 17, len(packed) - 1))
    z = subprocess.run(["zstd", "-qc"], input=data, capture_output=True, check=True).stdout
    assert _lift.unzstd(z, size) == data and _lift.unzstd(z + b"\0" * 99, size) == data, size
    assert refused(_lift.unzstd, z, size + 1) and refused(_lift.unzstd, z[:-1], size) and refused(_lift.unzstd, b"", size)
    assert not size or refused(_lift.unzstd, z, size - 1)
packed = yaz0(b"".join(r.choice((b"abcd", b"x" * 50, r.randbytes(2))) for _ in range(900)))
for _ in range(20000):   # (broken data may give anything, but not a crash)
    broken = bytearray(packed)
    for _ in range(3):
        broken[r.randrange(16, len(broken))] = r.randrange(256)
    refused(_lift.unyaz0, bytes(broken))
assert refused(_lift.unyaz0, b"Yaz0\0\0\0\x05" + bytes(8) + b"\0\0\0")   # a match before the start
print("fine: unyaz0 and unzstd")
