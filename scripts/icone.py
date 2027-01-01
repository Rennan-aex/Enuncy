"""Desenha src/enuncy.ico: o fio do ícone da bandeja, claro, sobre um quadro escuro, para aparecer em fundo claro e escuro.

O fio é o de draw_state, em src/tray.cpp, um pouco menor para caber no quadro. Só precisa do Python.
"""
import math
import struct
import zlib
from pathlib import Path

SIZES = 16, 20, 24, 32, 40, 48, 64, 128, 256
BACK, EDGE, INK = (0x15, 0x17, 0x1B), (0x3A, 0x3E, 0x46), (255, 255, 255)
FILE = Path(__file__).resolve().parents[1] / "src/enuncy.ico"


def thread():
    """O fio em uma tela de 16."""
    points = []
    for i in range(81):
        p = i / 80
        points.append((2.9 + 10.2 * p, 8 - math.sin(3 * math.pi * p) * 4 * math.sin(math.pi * (.8 * p + .1))))
    return list(zip(points, points[1:]))


def apart(x, y, line):
    (ax, ay), (bx, by) = line
    dx, dy = bx - ax, by - ay
    t = max(0, min(1, ((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy)))
    return math.hypot(x - ax - t * dx, y - ay - t * dy)


def draw(size):
    """Linhas de cima para baixo, em azul, verde, vermelho e opacidade. A borda de cada forma é suavizada em um ponto."""
    unit, lines = size / 16, thread()
    width = max(1.7, 1.5 / unit)
    rows = []
    for row in range(size):
        out = bytearray()
        for column in range(size):
            x, y = (column + .5) / unit, (row + .5) / unit
            # Distância até a borda do quadro, negativa por dentro.
            qx, qy = abs(x - 8) - 4, abs(y - 8) - 4
            box = math.hypot(max(qx, 0), max(qy, 0)) + min(max(qx, qy), 0) - 3.75
            solid = max(0, min(1, .5 - box * unit))
            edge = max(0, min(1, .5 + (box + .4) * unit)) if size >= 32 else 0
            near = [line for line in lines if line[0][0] - 2 <= x <= line[1][0] + 2]
            ink = max(0, min(1, .5 - (min((apart(x, y, line) for line in near), default=9) - width / 2) * unit))
            color = [b + (e - b) * edge for b, e in zip(BACK, EDGE)]
            color = [round(c + (i - c) * ink) for c, i in zip(color, INK)]
            out += bytes((*reversed(color), round(255 * solid))) if solid else bytes(4)
        rows.append(bytes(out))
    return rows


def png(rows):
    size = len(rows)
    chunk = lambda name, data: struct.pack(">I", len(data)) + name + data + struct.pack(">I", zlib.crc32(name + data))  # noqa: E731
    raw = b"".join(b"\0" + bytes(row[i + at] for i in range(0, 4 * size, 4) for at in (2, 1, 0, 3)) for row in rows)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b"")


def bitmap(rows):
    size = len(rows)
    mask = b"".join(sum(1 << (31 - x + at) for x in range(at, min(at + 32, size)) if not row[4 * x + 3]).to_bytes(4, "big") for row in reversed(rows) for at in range(0, size, 32))
    return struct.pack("<IiiHHIIiiII", 40, size, 2 * size, 1, 32, 0, 0, 0, 0, 0, 0) + b"".join(reversed(rows)) + mask


def icon():
    images = [png(draw(size)) if size == 256 else bitmap(draw(size)) for size in SIZES]
    at, head = 6 + 16 * len(SIZES), struct.pack("<HHH", 0, 1, len(SIZES))
    for size, data in zip(SIZES, images):
        head += struct.pack("<BBBBHHII", size % 256, size % 256, 0, 0, 1, 32, len(data), at)
        at += len(data)
    return head + b"".join(images)


if __name__ == "__main__":
    FILE.write_bytes(icon())
