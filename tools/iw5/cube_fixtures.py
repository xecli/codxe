"""Cube map fixtures for xenos_cube_layout_test.cpp: legacy cube .dds files (six faces, +X -X +Y -Y +Z -Z, each with its
mip levels) filled with deterministic noise, so every block of every face and level differs. OpenAssetTools'
XenonImageConverter then lays each one out as the console stores it (<name>.xbox360.img: the 112-byte image record and
the texture), and the test checks that CodXe IW5's cube writer puts every face and level at the same bytes.
Standard library only.
Usage: python -I cube_fixtures.py <output folder> <XenonImageConverter.exe>"""
import os
import random
import struct
import subprocess
import sys

# name, format, width, height, levels: one shaped like every stock sky (one level), and the mip-chain cases (the
# reflection probes are 64x64 A8R8G8B8 with 7 levels and a packed tail).
CASES = [
    ('cube_dxt1_256_1', 'DXT1', 256, 256, 1),
    ('cube_dxt1_256_9', 'DXT1', 256, 256, 9),
    ('cube_dxt5_128_8', 'DXT5', 128, 128, 8),
    ('cube_argb_64_7', 'ARGB', 64, 64, 7),
    ('cube_argb_32_1', 'ARGB', 32, 32, 1),
]


def level_size(fmt, w, h, level):
    w, h = max(w >> level, 1), max(h >> level, 1)
    if fmt == 'ARGB':
        return w * h * 4
    return max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * (8 if fmt == 'DXT1' else 16)


def header(fmt, w, h, levels):
    flags = 0x1 | 0x2 | 0x4 | 0x1000 | (0x20000 if levels > 1 else 0)
    caps = 0x1000 | 0x8 | (0x400000 if levels > 1 else 0)
    if fmt == 'ARGB':
        pf = struct.pack('<8I', 32, 0x41, 0, 32, 0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000)
    else:
        pf = struct.pack('<2I4s5I', 32, 0x4, fmt.encode(), 0, 0, 0, 0, 0)
    return (b'DDS ' + struct.pack('<7I', 124, flags, h, w, 0, 1, levels) + b'\0' * 44 + pf +
            struct.pack('<5I', caps, 0x200 | 0xFC00, 0, 0, 0))


def main():
    out, converter = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    for name, fmt, w, h, levels in CASES:
        rng = random.Random(name)
        body = b''.join(bytes(rng.getrandbits(8) for _ in range(level_size(fmt, w, h, level)))
                        for face in range(6) for level in range(levels))
        path = os.path.join(out, name + '.dds')
        with open(path, 'wb') as f:
            f.write(header(fmt, w, h, levels) + body)
        r = subprocess.run([converter, path], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        print(name, 'converter rc', r.returncode, r.stdout.strip()[-200:])


if __name__ == '__main__':
    main()
