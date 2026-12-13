#!/usr/bin/env python3
"""Convert a BizHawk Neo Geo DSY3 frame at the BIOS handoff to an m0boy boot profile."""

import argparse
from pathlib import Path
import struct
import zlib


def lz4_decompress(src, uncompressed_size):
    """Decode an LZ4 block (the format LZ4_compress_default produces) without a dependency."""
    out = bytearray()
    i = 0
    while i < len(src):
        token = src[i]
        i += 1
        literal = token >> 4
        if literal == 15:
            while True:
                b = src[i]
                i += 1
                literal += b
                if b != 255:
                    break
        out += src[i:i + literal]
        i += literal
        if i >= len(src):
            break
        offset = src[i] | src[i + 1] << 8
        i += 2
        match = token & 15
        if match == 15:
            while True:
                b = src[i]
                i += 1
                match += b
                if b != 255:
                    break
        match += 4
        start = len(out) - offset
        if start < 0:
            raise ValueError("invalid LZ4 block")
        if offset >= match:
            out += out[start:start + match]
        else:
            for _ in range(match):
                out.append(out[-offset])
    if len(out) != uncompressed_size:
        raise ValueError("LZ4 block size mismatch")
    return bytes(out)


def capture_frames(path, *, aligned=True):
    with path.open("rb") as stream:
        def read(size):
            data = stream.read(size)
            if len(data) != size:
                raise ValueError("truncated DSY3")
            return data

        def unpack(fmt):
            return struct.unpack("<" + fmt, read(struct.calcsize("<" + fmt)))

        if read(5) != b"DSY3" + bytes([aligned]) or unpack("I")[0] < 2:
            raise ValueError("unexpected DSY3 header or alignment")
        base = {}
        while stream.peek(1):
            header = read(4)
            if header == b"DSIX":  # Snapshot index at the end of a closed capture.
                break
            frame, = struct.unpack("<I", header)
            count, = unpack("H")
            blocks = {}
            for _ in range(count):
                length, = unpack("B")
                name = read(length).decode("ascii")
                kind, length = unpack("BI")
                packed = None
                if kind == 2:   # LZ4-packed block: u32 clen, u32 inner size, then [inner kind][payload]
                    clen, inner_size = unpack("II")
                    packed = lz4_decompress(read(clen), inner_size + 1)
                    kind = packed[0]

                at = 1
                def take(n):
                    if packed is not None:
                        nonlocal at
                        r = packed[at:at + n]
                        at += n
                        return r
                    return read(n)

                if kind == 0:
                    data = take(length)
                elif kind == 1 and len(base.get(name, b"")) == length:
                    data = bytearray(base[name])
                    runs, = struct.unpack("<I", take(4))
                    end = 0
                    for _ in range(runs):
                        offset, size = struct.unpack("<II", take(8))
                        if offset < end or offset + size > length:
                            raise ValueError(f"invalid DSY3 delta in {name}")
                        end = offset + size
                        data[offset:end] = take(size)
                else:
                    raise ValueError(f"invalid DSY3 block in {name}")
                blocks[name] = data
            yield frame, blocks
            base = blocks


def capture_frame(path, wanted):
    for frame, blocks in capture_frames(path):
        if frame == wanted:
            return blocks
        if frame > wanted:
            break
    raise ValueError(f"frame {wanted} is missing")


def encode_profile(blocks, schema, frame):
    items = {}
    for line in schema.read_text().splitlines():
        device, offset, size, name = line.split("\t")
        offset, size = int(offset), int(size)
        items[device, name] = blocks[device][offset:offset + size]
        if len(items[device, name]) != size:
            raise ValueError(f"invalid native state for {device}/{name}")

    def item(device, name):
        return items["bz_" + device, "0/" + name]

    def value(device, name):
        return int.from_bytes(item(device, name), "little")

    sec, attosec, screen_frame, to_top = struct.unpack("<qqqd", blocks["bz_timing"])
    phase = -round(to_top * 12_000_000) % 202752
    cycle = (sec * 10**18 + attosec) * 12_000_000
    cycle = (cycle + 5 * 10**17) // 10**18
    pc, = struct.unpack("<I", blocks["main_pc"])
    if cycle != frame * 202752 or screen_frame != frame - 1 or pc & 1:
        raise ValueError("expected the Neo Geo movie's frame boundary")
    vectors = value("board", "m_use_cart_vectors")
    if vectors != 1 or not (0x80 <= pc < 0x100000 or 0xc00000 <= pc < 0xc20000):
        raise ValueError("capture must be at the MVS-to-cartridge handoff")
    sys = value("systemlatch", "m_q")
    irq = (value("board", "m_irq3_pending") |
           value("board", "m_display_position_interrupt_pending") << 1 |
           value("board", "m_vblank_interrupt_pending") << 2)
    if value("board", "m_display_position_interrupt_control") & 0x90:
        raise ValueError("the boot profile requires the raster timer to be disabled")
    vmode = (value("spritegen", "m_auto_animation_speed") << 8 |
             value("board", "m_display_position_interrupt_control") |
             value("spritegen", "m_auto_animation_disabled") << 3)
    rtc = "upd4990a"
    rtc_pins = value(rtc, "m_data_in") | value(rtc, "m_clk") << 1 | value(rtc, "m_stb") << 2
    rtc_shift = item(rtc, "m_shift_reg")
    command = value(rtc, "m_c")
    if command != 1:
        raise ValueError("expected the BIOS to leave the RTC in shift mode")

    payload = bytearray(struct.pack("<4sIII", b"NGB2", frame, value("board", "m_bank_base"), phase))
    payload += item("maincpu", "REG_D()")
    payload += struct.pack("<II", pc, value("maincpu", "REG_USP()"))
    payload += blocks["bz_main_sr"]
    payload += b"".join(item("audiocpu", name) for name in (
        "AF", "BC", "DE", "HL", "m_af2.w.l", "m_bc2.w.l", "m_de2.w.l", "m_hl2.w.l",
        "IX", "IY", "SP", "PC"))
    payload += bytes(value("audiocpu", name) for name in (
        "m_i", "m_r", "m_r2", "m_im", "m_iff1", "m_iff2", "m_halt", "m_after_ei", "m_nmi_pending"))
    payload += struct.pack("<I4H", value("board", "m_display_counter"),
                           value("spritegen", "m_vram_offset"), value("spritegen", "m_vram_modulo"),
                           value("spritegen", "m_vram_read_buffer"), vmode)
    payload += bytes((sys, irq, value("spritegen", "m_auto_animation_counter"),
                      value("spritegen", "m_auto_animation_frame_counter"),
                      value("soundlatch", "m_latched_value"), value("soundlatch2", "m_latched_value"),
                      value("soundlatch", "m_latch_written"), value("audionmi", "m_state") >> 1 & 1,
                      rtc_pins, command, rtc_shift[6], value(rtc, "m_tp"), value(rtc, "m_data_out")))
    payload += rtc_shift[:6]
    for name, size in (("wram", 65536), ("sram", 65536), ("zram", 2048),
                       ("palette", 16384), ("vram", 69632)):
        if len(blocks[name]) != size:
            raise ValueError(f"invalid size of {name}")
        payload += blocks[name]
    return payload + struct.pack("<I", zlib.crc32(payload))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path)
    parser.add_argument("frame", type=int)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    frame = capture_frame(args.capture, args.frame)
    profile = encode_profile(frame, args.capture.with_name("mame-items.tsv"), args.frame)
    args.output.write_bytes(profile)


if __name__ == "__main__":
    try:
        main()
    except (OSError, KeyError, ValueError, struct.error) as error:
        raise SystemExit(f"Neo Geo boot profile: {error}") from None
