#!/usr/bin/env python3
"""Rebuilds data/hd with Real-ESRGAN (model realesr-animevideov3, 4x).

Usage: python3 tools/upscale_ai.py path/to/realesrgan-ncnn-vulkan

The program and its models/ folder come from
https://github.com/xinntao/Real-ESRGAN/releases/tag/v0.2.5.0
Needs build/upscale (make hd), whose MMPX output gives the transparency mask,
so edges stay hard. Each 32x32 block is padded with the blocks next to it in
the game (level faces, sprite set grids) so that no seam shows between them.
"""
import collections
import glob
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib

MODEL = "realesr-animevideov3"
PAD = 8
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, "data")


def read_png(path):
    """Rows of pixels, and the palette: indices if indexed, else RGB tuples."""
    d = open(path, "rb").read()
    i, idat, pal = 8, b"", None
    while i < len(d):
        n = struct.unpack(">I", d[i:i + 4])[0]
        tag, chunk = d[i + 4:i + 8], d[i + 8:i + 8 + n]
        i += 12 + n
        if tag == b"IHDR":
            w, h, depth, kind = struct.unpack(">IIBB", chunk[:10])
        elif tag == b"PLTE":
            pal = [tuple(chunk[k:k + 3]) for k in range(0, n, 3)]
        elif tag == b"IDAT":
            idat += chunk
    channels = {2: 3, 3: 1, 6: 4}[kind]
    bpp, stride = max(1, channels * depth // 8), (w * channels * depth + 7) // 8
    raw, prev, rows = zlib.decompress(idat), bytearray(stride), []
    for y in range(h):
        f = raw[y * (stride + 1)]
        r = bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for x in range(stride):
            a = r[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if f == 1:
                r[x] = (r[x] + a) & 255
            elif f == 2:
                r[x] = (r[x] + b) & 255
            elif f == 3:
                r[x] = (r[x] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c
                pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                r[x] = (r[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        prev = r
        if kind == 3:
            rows.append([r[x * depth // 8] >> (8 - depth - x * depth % 8) & ((1 << depth) - 1) for x in range(w)])
        else:
            rows.append([tuple(r[x * channels:x * channels + 3]) for x in range(w)])
    return rows, pal


def write_png(path, rows):
    """8-bit RGB or RGBA, by the length of the pixel tuples."""
    def chunk(tag, c):
        return struct.pack(">I", len(c)) + tag + c + struct.pack(">I", zlib.crc32(tag + c))
    kind = 6 if len(rows[0][0]) == 4 else 2
    raw = b"".join(b"\0" + bytes(v for p in r for v in p) for r in rows)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", len(rows[0]), len(rows), 8, kind, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def most_common(counts):
    return {k: c.most_common(1)[0][0] for k, c in counts.items()}


def wall_neighbours():
    """Level faces: 4 strips left to right, each a top and a bottom block."""
    near = collections.defaultdict(collections.Counter)  # (block, dx, dy)
    for path in sorted(glob.glob(DATA + "/levels/area*.bin")):
        words = struct.unpack(">2048H", open(path, "rb").read(4096))
        for f in range(0, len(words), 8):
            face = words[f:f + 8]
            for s in range(4):
                top, bottom = face[s * 2], face[s * 2 + 1]
                near[top, 0, 1][bottom] += 1
                near[bottom, 0, -1][top] += 1
                for row, block in enumerate((top, bottom)):
                    near[block, -1, 0][face[(s - 1) % 4 * 2 + row]] += 1
                    near[block, 1, 0][face[(s + 1) % 4 * 2 + row]] += 1
    return most_common(near)


def set_neighbours(path):
    """Sprite parts: grids of block numbers, rows split by "/", "m" mirrored."""
    near = collections.defaultdict(collections.Counter)
    for line in open(path):
        if not line.startswith("part"):
            continue
        grid = [[(int(c.rstrip("m")), c.endswith("m")) for c in row.split()]
                for row in line.split(":")[1].split("/")]
        for y, row in enumerate(grid):
            for x, (block, mirrored) in enumerate(row):
                for dx, dy in ((-1, 0), (1, 0), (0, -1), (0, 1)):
                    if 0 <= y + dy < len(grid) and 0 <= x + dx < len(grid[y + dy]):
                        other, other_mirrored = grid[y + dy][x + dx]
                        if other_mirrored == mirrored:
                            near[block, -dx if mirrored else dx, dy][other] += 1
    return most_common(near)


def pad_block(img, pal, cols, count, n, near):
    """Block n with PAD pixels of its neighbours, transparent pixels filled
    with the colours next to them."""
    size = len(img[0]) // cols

    def pixel(block, x, y):
        i = img[block // cols * size + y][block % cols * size + x]
        return pal[i] if i else None

    def at(x, y):
        dx, dy = (x >= size) - (x < 0), (y >= size) - (y < 0)
        block = n
        if dy and (n, 0, dy) in near and near[n, 0, dy] < count:
            block, y = near[n, 0, dy], y - dy * size
        else:
            y = min(max(y, 0), size - 1)
        if dx and (block, dx, 0) in near and near[block, dx, 0] < count:
            block, x = near[block, dx, 0], x - dx * size
        else:
            x = min(max(x, 0), size - 1)
        return pixel(block, x, y)

    px = [[at(x, y) for x in range(-PAD, size + PAD)] for y in range(-PAD, size + PAD)]
    side = size + 2 * PAD
    while any(None in r for r in px) and any(c for r in px for c in r):
        grown = [r[:] for r in px]
        for y in range(side):
            for x in range(side):
                if px[y][x] is None:
                    for u, v in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                        if 0 <= u < side and 0 <= v < side and px[v][u] is not None:
                            grown[y][x] = px[v][u]
                            break
        px = grown
    return [[c or (0, 0, 0) for c in r] for r in px]


def clamp(color, source, x, y):
    """Anti-ringing: keeps a 4x output pixel inside the range of the four
    source pixels around it (the model draws dark halos beside bright lines)."""
    sx, sy = int((x + 0.5) / 4 - 0.5 + PAD), int((y + 0.5) / 4 - 0.5 + PAD)
    near = source[sy][sx], source[sy][sx + 1], source[sy + 1][sx], source[sy + 1][sx + 1]
    return tuple(min(max(v, min(c)), max(c)) for v, c in zip(color, zip(*near)))


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    exe = os.path.abspath(sys.argv[1])
    upscale = os.path.join(ROOT, "build", "upscale")
    files = ["gfx/wallblocks.png", "view/objects.png"]
    files += sorted("view/" + os.path.basename(f) for f in glob.glob(DATA + "/view/set_*.png"))
    with tempfile.TemporaryDirectory() as tmp:
        # The MMPX sheets of a copy of the originals: the transparency mask.
        for f in files:
            os.makedirs(os.path.dirname(f"{tmp}/mask/{f}"), exist_ok=True)
            shutil.copy(f"{DATA}/{f}", f"{tmp}/mask/{f}")
        subprocess.run([upscale, tmp + "/mask"], check=True, stdout=subprocess.DEVNULL)
        os.makedirs(tmp + "/in")
        os.makedirs(tmp + "/out")
        sheets, sources = [], {}
        walls = wall_neighbours()
        for f in files:
            img, pal = read_png(f"{DATA}/{f}")
            cols = 16 if f.startswith("gfx/") else 1
            count = cols * (len(img) // (len(img[0]) // cols))
            name = os.path.basename(f)[:-4]
            txt = f"{DATA}/{f[:-4]}.txt"
            near = walls if cols == 16 else set_neighbours(txt) if os.path.exists(txt) else {}
            for n in range(count):
                sources[name, n] = pad_block(img, pal, cols, count, n, near)
                write_png(f"{tmp}/in/{name}_{n:04}.png", sources[name, n])
            sheets.append((f, name, cols, count))
        subprocess.run([exe, "-i", tmp + "/in", "-o", tmp + "/out", "-m",
                        os.path.join(os.path.dirname(exe), "models"), "-n", MODEL, "-s", "4", "-f", "png"],
                       check=True, stderr=subprocess.DEVNULL)
        results = []
        for f, name, cols, count in sheets:
            mask = read_png(f"{tmp}/mask/hd/{f}")[0]
            size = len(mask[0]) // cols
            sheet = [[(0, 0, 0, 0)] * len(mask[0]) for _ in mask]
            for n in range(count):
                block = read_png(f"{tmp}/out/{name}_{n:04}.png")[0]
                x0, y0 = n % cols * size, n // cols * size
                for y in range(size):
                    for x in range(size):
                        if mask[y0 + y][x0 + x]:
                            color = block[y + PAD * 4][x + PAD * 4]
                            sheet[y0 + y][x0 + x] = clamp(color, sources[name, n], x, y) + (255,)
            results.append((f, sheet))
        # Written only once every sheet has been built.
        for f, sheet in results:
            write_png(f"{DATA}/hd/{f}", sheet)
            print(f"data/hd/{f}")


if __name__ == "__main__":
    main()
