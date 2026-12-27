"""Draws the pictures of how-it-works.md: python3 docs/charts.py. The numbers are from the PS5's own log and app/NOTES.md."""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
BLUE, ORANGE, INK, SOFT, GRID = "#257de0", "#f47230", "#191919", "#666666", "#e6e6e6"
# seconds, MB of C written, MB compiled: builder.txt of the run of 1302 s
RUN = [(74, 0, 0), (104.6, 0, 0), (135.2, 62, 23), (166.1, 114, 71), (196.8, 165, 126), (261.8, 282, 191), (349, 423, 251), (448.5, 573, 303), (574.2, 761, 365),
       (660.1, 885, 476), (735.1, 988, 582), (835.1, 1137, 748), (922.4, 1271, 893), (1010.3, 1412, 1026), (1117.1, 1497, None), (1258.1, 1497, 1416), (1295.3, 1497, 1497)]
# threads and heap, MB of generated C, seconds
SPEED = [("1 thread, ps5-kit's heap", 4.3, 28.1), ("1 thread, own heap", 4.3, 23.4), ("12 threads, ps5-kit's heap", 102.5, 138.1), ("8 threads, own heap", 102.5, 107.3),
         ("12 threads, own heap", 102.5, 85.4), ("13 threads, own heap", 111.0, 104.9)]


def text(x, y, s, size=13, color=INK, anchor="start", bold=False):
    return '<text x="%g" y="%g" font-size="%d" fill="%s" text-anchor="%s"%s>%s</text>' % (x, y, size, color, anchor, ' font-weight="600"' if bold else "", s)


def save(name, height, title, parts):
    with open(os.path.join(HERE, name), "w") as f:
        f.write('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 860 %d" font-family="-apple-system,Segoe UI,Helvetica,Arial,sans-serif" role="img">\n<title>%s</title>\n'
                '<rect width="860" height="%d" rx="8" fill="#ffffff"/>\n%s\n</svg>\n' % (height, title, height, "\n".join(parts)))


def timeline():
    x, y = lambda s: 70 + s / 1302 * 740, lambda mb: 350 - mb / 1600 * 250
    p = [text(24, 34, "Writing C and compiling it at the same time", 17, bold=True), text(24, 56, "MB of C over the minutes of one build on the PS5", 13, SOFT)]
    for i, (name, color) in enumerate((("Written by the lifter", BLUE), ("Compiled", ORANGE))):
        p += ['<rect x="%d" y="69" width="14" height="4" rx="2" fill="%s"/>' % (24 + i * 170, color), text(44 + i * 170, 76, name, 13)]
    for mb in range(0, 1601, 400):
        p += ['<line x1="70" x2="810" y1="%g" y2="%g" stroke="%s"/>' % (y(mb), y(mb), GRID), text(60, y(mb) + 4, "{:,}".format(mb), 12, SOFT, "end")]
    p += [text(x(m * 60), 372, str(m), 12, SOFT, "middle") for m in range(0, 21, 5)] + [text(810, 372, "minutes", 12, SOFT, "end")]
    for at, color in ((1, BLUE), (2, ORANGE)):
        points = [(x(r[0]), y(r[at])) for r in RUN if r[at] is not None]
        p.append('<polyline points="%s" fill="none" stroke="%s" stroke-width="2" stroke-linejoin="round" stroke-linecap="round"/>' % (" ".join("%.1f,%.1f" % q for q in points), color))
    p += ['<circle cx="%g" cy="%g" r="5" fill="%s" stroke="#ffffff" stroke-width="2"/>' % (x(1295.3), y(1497), ORANGE), text(x(1295.3), y(1497) - 12, "1,497 MB", 13, INK, "end", True)]
    save("timeline.svg", 392, "MB of C written and compiled during one build", p)


def speed():
    p = [text(24, 34, "How fast the PS5 compiles", 17, bold=True), text(24, 56, "MB of generated C a second; short runs", 13, SOFT)]
    scale = 480 / 1.2
    for i, (name, mb, seconds) in enumerate(SPEED):
        y, w = 80 + i * 36, mb / seconds * scale
        p += [text(238, y + 15, name, 13, INK, "end"), '<path d="M250 %d h%.1f q4 0 4 4 v12 q0 4 -4 4 h-%.1f z" fill="%s"/>' % (y, w - 4, w - 4, BLUE),
              text(258 + w, y + 15, "%.2f" % (mb / seconds), 13, INK, bold=i == 4)]
    p.append('<line x1="250" x2="250" y1="74" y2="%d" stroke="#c8c8c8"/>' % (80 + len(SPEED) * 36 - 8))
    save("speed.svg", 80 + len(SPEED) * 36 + 8, "Compile speed by threads and memory allocator", p)



def box(x, y, w, h, title, lines=(), strong=False):
    p = ['<rect x="%g" y="%g" width="%g" height="%g" rx="10" fill="%s" stroke="%s"/>' % (x, y, w, h, "#e9f2fd" if strong else "#f6f6f6", BLUE if strong else "#d0d0d0")]
    top = y + h / 2 + 5 - 9 * len(lines)
    p.append(text(x + w / 2, top, title, 14, anchor="middle", bold=True))
    return p + [text(x + w / 2, top + 18 * (i + 1), l, 12, SOFT, "middle") for i, l in enumerate(lines)]


def arrow(points, dashed=False):
    (a, b), (c, d) = points[-2:]
    dx, dy = (c > a) - (c < a), (d > b) - (d < b)
    line = " ".join("%g,%g" % q for q in points[:-1] + [(c - 6 * dx, d - 6 * dy)])
    head = "%g,%g %g,%g %g,%g" % (c, d, c - 9 * dx - 5 * dy, d - 9 * dy - 5 * dx, c - 9 * dx + 5 * dy, d - 9 * dy + 5 * dx)
    return ['<polyline points="%s" fill="none" stroke="#777777" stroke-width="1.5" stroke-linejoin="round"%s/><polygon points="%s" fill="#777777"/>' % (
        line, ' stroke-dasharray="5 4"' if dashed else "", head)]


def job():
    w, h, step = 180, 84, 211
    at = lambda i, row: (24 + i * step, 64 + row * 156)
    top = [("Your .nup file", ["your own dump"]), ("Read and check", ["the program's SHA-256"]), ("Lifter", ["ARM64 to C"]), ("Clang", ["C to x86-64"])]
    low = [("The game's app", ["loads it and plays"]), ("game_code.so", ["450 MB"]), ("LLD", ["350 objects to 1 file"])]
    p = [text(24, 34, "From your dump to the game", 17, bold=True)]
    for i, (t, l) in enumerate(top):
        p += box(*at(i, 0), w, h, t, l, 0 < i)
        if i:
            p += arrow([(at(i - 1, 0)[0] + w, 106), (at(i, 0)[0], 106)])
    for i, (t, l) in enumerate(low):
        p += box(*at(i, 1), w, h, t, l, i == 2)
        if i:
            p += arrow([(at(i, 1)[0], 262), (at(i - 1, 1)[0] + w, 262)])
    p += arrow([(at(3, 0)[0] + 90, 148), (at(3, 0)[0] + 90, 262), (at(2, 1)[0] + w, 262)])
    p += arrow([(114, 148), (114, 220)], True) + [text(126, 188, "pictures, sound, levels", 12, SOFT)]
    p += ['<rect x="24" y="327" width="14" height="14" rx="4" fill="#e9f2fd" stroke="%s"/>' % BLUE, text(46, 339, "done by Mochi Builder on the PS5", 12, SOFT)]
    save("job.svg", 360, "The steps from a .nup file to the running game", p)


def together():
    p = [text(24, 34, "Everything at the same time", 17, bold=True)]
    p += box(24, 120, 160, 84, "Lifter", ["1 thread, Python"], True) + box(300, 120, 140, 84, "Queue", ["at most 400 MB"])
    for i in range(12):
        p += ['<rect x="%g" y="%g" width="44" height="34" rx="6" fill="#e9f2fd" stroke="%s"/>' % (510 + i % 4 * 52, 105 + i // 4 * 42, BLUE), text(532 + i % 4 * 52, 127 + i // 4 * 42, "%d" % (i + 1), 12, SOFT, "middle")]
    p += [text(612, 92, "12 compiler threads", 14, anchor="middle", bold=True)]
    p += arrow([(184, 162), (300, 162)]) + [text(242, 150, "pieces of C", 12, SOFT, "middle"), text(242, 182, "about 4 MB", 12, SOFT, "middle")] + arrow([(440, 162), (504, 162)])
    p += box(530, 290, 164, 70, "350 objects", ["on the disk"]) + arrow([(612, 229), (612, 290)])
    p += box(300, 290, 140, 70, "LLD", ["the linker"], True) + arrow([(530, 325), (440, 325)]) + box(24, 290, 160, 70, "game_code.so", ["450 MB"]) + arrow([(300, 325), (184, 325)])
    p += arrow([(104, 120), (104, 64), (612, 64), (612, 76)], True) + [text(350, 57, "helps to compile when it is done", 12, SOFT, "middle")]
    save("together.svg", 384, "The lifter, the queue, the compiler threads and the linker", p)


timeline()
speed()
job()
together()
