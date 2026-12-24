"""End-to-end ARM1136 test for the CP-9971 Game Boy Color emulator (gnuboy).

Builds a minimal legal CGB test ROM (MBC3 + Timer + RAM + Battery, 32 KiB SRAM),
compresses it with xz (rom.gbc.xz), and runs the static ARMv6 binary twice under
qemu-arm to prove:
  1. Decompression of .gbc.xz into RAM
  2. True CGB color rendering scaled 3x into 640x480x32 framebuffer
  3. Persistent 32 KiB SRAM (.sav) + RTC (.rtc) write on exit and reload on next boot
"""
from pathlib import Path
import lzma
import os
import struct
import subprocess as sp
import sys
import tempfile

gbc_bin = Path(sys.argv[1]).resolve()
qemu = os.getenv("QEMU", "qemu-arm")


def make_test_rom() -> bytes:
    rom = bytearray(32768)
    # Entry point at 0x0100: nop; jp 0x0150
    rom[0x0100:0x0104] = bytes([0x00, 0xC3, 0x50, 0x01])
    rom[0x0134:0x013E] = b"CP9971TEST"
    rom[0x0143] = 0xC0  # CGB-only color mode
    rom[0x0147] = 0x10  # MBC3 + TIMER + RAM + BATTERY
    rom[0x0148] = 0x00  # 32 KiB ROM
    rom[0x0149] = 0x03  # 32 KiB SRAM (4 banks x 8 KiB)
    # Header checksum
    chk = 0
    for a in range(0x0134, 0x014D):
        chk = (chk - rom[a] - 1) & 0xFF
    rom[0x014D] = chk

    # Game Boy Z80-like machine code at 0x0150:
    # - Enable MBC3 SRAM: LD A, 0x0A; LD (0x0000), A; XOR A; LD (0x4000), A
    # - Check 0xA000..0xA003 for 'S','A','V','E'; if not found write it + count=1,
    #   else increment count at 0xA004.
    # - Set CGB BG Palette 0 color 0 to bright cyan/teal (RGB555: R=4,G=28,B=26 -> 0x6B84)
    #   and turn LCD ON (0x91 -> FF40), then loop forever.
    code = bytearray()
    def emit(*bs): code.extend(bs)
    emit(0xF3)                          # di
    emit(0x3E, 0x0A, 0xEA, 0x00, 0x00)  # ld a, 0x0A; ld (0x0000), a (SRAM enable)
    emit(0xAF, 0xEA, 0x00, 0x40)        # xor a; ld (0x4000), a (SRAM bank 0)
    emit(0xFA, 0x00, 0xA0)              # ld a, (0xA000)
    emit(0xFE, ord('S'))                # cp 'S'
    j_inc = len(code) + 1
    emit(0x28, 0x00)                    # jr z, inc_label (patched below)
    # First boot: initialize SRAM marker "SAVE" + counter=1
    for i, ch in enumerate(b"SAVE\x01"):
        emit(0x3E, ch, 0xEA, i, 0xA0)
    j_pal = len(code) + 1
    emit(0x18, 0x00)                    # jr pal_label (patched below)
    # inc_label: increment counter at 0xA004
    inc_off = len(code)
    code[j_inc] = (inc_off - (j_inc + 1)) & 0xFF
    emit(0xFA, 0x04, 0xA0)              # ld a, (0xA004)
    emit(0x3C)                          # inc a
    emit(0xEA, 0x04, 0xA0)              # ld (0xA004), a
    # pal_label: set CGB BG palette 0 color 0 = RGB555(R=4,G=28,B=26) = 0x6B84
    pal_off = len(code)
    code[j_pal] = (pal_off - (j_pal + 1)) & 0xFF
    emit(0x3E, 0x80, 0xE0, 0x68)        # ld a, 0x80 (auto-inc); ldh (FF68 BCPS), a
    emit(0x3E, 0x84, 0xE0, 0x69)        # low byte 0x84 -> FF69 BCPD
    emit(0x3E, 0x6B, 0xE0, 0x69)        # high byte 0x6B -> FF69 BCPD
    emit(0x3E, 0x91, 0xE0, 0x40)        # ld a, 0x91; ldh (FF40 LCDC), a (LCD on, BG on)
    emit(0x18, 0xFE)                    # jr -2 (infinite loop)

    rom[0x0150:0x0150 + len(code)] = code
    return bytes(rom)


with tempfile.TemporaryDirectory() as td:
    d = Path(td)
    fb = d / "lab.fb"
    fb.write_bytes(b"\x00" * (640 * 480 * 4))
    rom_xz = d / "rom.gbc.xz"
    rom_xz.write_bytes(lzma.compress(make_test_rom(), check=lzma.CHECK_CRC32))
    env = os.environ.copy()
    env["GBC_FB"] = str(fb)
    env["GBC_SAVEDIR"] = str(d)
    env["GBC_KEYS"] = "/dev/null"

    # Boot 1: load rom.gbc.xz with --save containing a dot, render 8 frames, save SRAM (counter=1) + RTC
    # Also send '#' (0x20c) via keys file to test PackBits-RLE save state (.st) creation.
    kfile = d / "keys.bin"
    kfile.write_bytes(struct.pack("<IIHHiIIHHi", 0, 0, 1, 0x20c, 1, 0, 0, 1, 0x20c, 0))
    env["GBC_KEYS"] = str(kfile)
    r1 = sp.run([qemu, "-cpu", "arm1136", str(gbc_bin), "--vol=0", "--save=dr.test", "--frames=8"],
                env=env, timeout=20)
    assert r1.returncode == 0, f"Run 1 failed: {r1.returncode}"
    sav = d / "dr.test.sav"
    rtc = d / "dr.test.rtc"
    st  = d / "dr.test.st"
    assert sav.exists() and sav.stat().st_size == 32768, "Missing/bad 32 KiB dr.test.sav"
    assert rtc.exists() and rtc.stat().st_size > 0, "Missing dr.test.rtc"
    assert st.exists() and st.read_bytes()[:4] == b"GS1\x00", "Missing/bad RLE save state dr.test.st"
    data1 = sav.read_bytes()
    assert data1[:5] == b"SAVE\x01", f"Unexpected SRAM boot 1: {data1[:8]!r}"

    # Verify true CGB color in center of 3x scaled viewport (pixel 320, 240)
    raw = fb.read_bytes()
    off = (240 * 640 + 320) * 4
    b, g, r, a = raw[off], raw[off + 1], raw[off + 2], raw[off + 3]
    assert a == 255 and g > 180 and b > 160 and r < 80, f"Unexpected CGB color: RGBA=({r},{g},{b},{a})"

    # Verify sidebars are 100% clean (pure 0x080f20, no drawn touch buttons)
    want_bg = bytes([0x20, 0x0f, 0x08, 0xff])
    for y in (60, 150, 240, 380):
        for x in (20, 60, 580, 620):
            o = (y * 640 + x) * 4
            assert raw[o:o+4] == want_bg, f"Unexpected sidebar pixel at ({x},{y}): {raw[o:o+4].hex()}"

    # Seed a known RTC value (carry=0, stop=0, day=7, hour=11, min=22, sec=33, tick=0)
    rtc.write_text("0 0 7 11 22 33 00\n0\n")
    kfile.write_bytes(b"")

    # Boot 2: reload dr.test.sav (counter 1 -> 2) and reload RTC, verify persistence
    r2 = sp.run([qemu, "-cpu", "arm1136", str(gbc_bin), "--vol=0", "--save=dr.test", "--frames=6"],
                env=env, timeout=20)
    assert r2.returncode == 0, f"Run 2 failed: {r2.returncode}"
    data2 = sav.read_bytes()
    assert data2[:5] == b"SAVE\x02", f"SRAM reload failed: {data2[:8]!r}"
    rtc_parts = rtc.read_text().strip().split()
    assert len(rtc_parts) >= 4 and rtc_parts[2] == "7" and rtc_parts[3] == "11", f"RTC reload failed: {rtc_parts!r}"

    # Boot 3: press '1' (0x202) to load the RLE save state from Boot 1 (restores counter=1)
    kfile.write_bytes(struct.pack("<IIHHiIIHHi", 0, 0, 1, 0x202, 1, 0, 0, 1, 0x202, 0))
    r3 = sp.run([qemu, "-cpu", "arm1136", str(gbc_bin), "--vol=0", "--save=dr.test", "--frames=6"],
                env=env, timeout=20)
    assert r3.returncode == 0, f"Run 3 (save state load) failed: {r3.returncode}"
    assert sav.read_bytes()[:5] == b"SAVE\x01", "Save state load did not restore Boot-1 SRAM"

    # Boot 4: verify corrupted/truncated ROM fails cleanly without crashing
    bad_rom = d / "tiny.gbc"
    bad_rom.write_bytes(b"BAD")
    r4 = sp.run([qemu, "-cpu", "arm1136", str(gbc_bin), "--vol=0", "--frames=2", str(bad_rom)],
                env=env, timeout=10)
    assert r4.returncode == 11, f"Expected exit 11 on truncated ROM, got {r4.returncode}"

print("PASS GBC .gbc.xz load, 3x CGB render, clean borders, SRAM + RTC + SaveState + bad-ROM guard on ARM1136")
