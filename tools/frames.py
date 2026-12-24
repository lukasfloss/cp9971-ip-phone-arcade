"""Convert frame-*.raw RGBA dumps from ./tests into preview PNGs (stdlib only)."""
from pathlib import Path
import struct
import zlib


def png_chunk(tag: bytes, data: bytes) -> bytes:
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def export_fb(start: int, count: int, cols: int, scale: int, name: str) -> None:
    raw = [Path(f"frame-{start + i}.raw").read_bytes() for i in range(count)]
    rows = count // cols
    w, h = 320 * cols * scale, 240 * rows * scale
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    out = bytearray()
    for y in range(h):
        out.append(0)  # PNG filter type 0
        sy = y // scale
        tile_r, ly = divmod(sy, 240)
        row_bytes = bytearray(w * 3)
        for tc in range(cols):
            src = raw[tile_r * cols + tc]
            base_s = ly * 320 * 4
            base_d = tc * 320 * scale * 3
            for lx in range(320):
                q = base_s + lx * 4
                rgb = bytes((src[q + 2], src[q + 1], src[q]))
                for sx in range(scale):
                    o = base_d + (lx * scale + sx) * 3
                    row_bytes[o:o + 3] = rgb
        out.extend(row_bytes)
    png = b"\x89PNG\r\n\x1a\n" + png_chunk(b"IHDR", ihdr) + png_chunk(b"IDAT", zlib.compress(bytes(out), 9)) + png_chunk(b"IEND", b"")
    Path(f"{name}.png").write_bytes(png)


export_fb(0, 1, 1, 2, "menue")
export_fb(1, 8, 2, 2, "spiele")
export_fb(9, 1, 1, 2, "optionen")
export_fb(10, 1, 1, 2, "freedoom")
