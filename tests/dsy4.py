"""DSY4 helpers for the tests: a minimal reader (streams written with DEEPEEL_DSY_SNAP=1 DEEPEEL_DSY_COMPRESS=0: every record complete,
every block kind 0, raw) and a writer of the same shape (`wrap` turns the plain layout "magic, then records {u32 frame, u16 blocks,
blocks {u8 name length, name, u32 length, bytes}}" that the tests assemble into a DSY4 capture).  desync/desync/docs/DSY4.fr.md describes the format."""
import struct

ENV = {"DEEPEEL_DSY_SNAP": "1", "DEEPEEL_DSY_COMPRESS": "0"}
_M = (1 << 64) - 1
_K = 0xFF51AFD7ED558CCD


def block_hash(data):
    """dp_dsy_hash (src/core/desync.c) in Python."""
    h = [0x9E3779B97F4A7C15, 0xC2B2AE3D27D4EB4F, 0x165667B19E3779F9, 0x27D4EB2F165667C5]
    i, n = 0, len(data)
    while i + 32 <= n:
        for k in range(4):
            v = struct.unpack_from("<Q", data, i + k * 8)[0]
            h[k] = ((h[k] ^ v) * _K) & _M
            h[k] ^= h[k] >> 29
        i += 32
    while i + 8 <= n:
        v = struct.unpack_from("<Q", data, i)[0]
        h[0] = ((h[0] ^ v) * _K) & _M
        h[0] ^= h[0] >> 29
        i += 8
    t = 0
    for s, b in enumerate(data[i:]):
        t |= b << (8 * s)
    h[1] = ((h[1] ^ t ^ n) * _K) & _M
    rot = lambda x, r: ((x << r) | (x >> (64 - r))) & _M
    r = h[0] ^ rot(h[1], 7) ^ rot(h[2], 13) ^ rot(h[3], 29)
    r ^= r >> 32
    r = (r * _K) & _M
    return r ^ (r >> 29)


def header(aligned=1, interval=1, meta=b""):
    return b"DSY4" + bytes([1 if aligned else 0]) + struct.pack("<II", interval, len(meta)) + meta


def record(frame, blocks, tick=0):
    out = struct.pack("<IHBQ", frame, len(blocks), 1, tick)
    for name, data in blocks:
        n = name.encode(); data = bytes(data)
        out += bytes([len(n)]) + n + struct.pack("<BBIQI", 0, 0, len(data), block_hash(data), len(data)) + data
    return out


def wrap(plain):
    """plain: b"DSY1" or b"DSY2" (the magic only says free-running or aligned) + records in the plain layout -> a DSY4 capture."""
    aligned = plain[:4] == b"DSY2"
    off, out = 4, bytearray(header(aligned))
    while off < len(plain):
        frame, n = struct.unpack_from("<IH", plain, off); off += 6
        blocks = []
        for _ in range(n):
            nl = plain[off]; name = plain[off + 1:off + 1 + nl].decode(); off += 1 + nl
            ln, = struct.unpack_from("<I", plain, off); off += 4
            blocks.append((name, plain[off:off + ln])); off += ln
        out += record(frame, blocks)
    return bytes(out)


def read(payload):
    """[(frame, [(name, bytes), ...]), ...] of a capture written with ENV."""
    assert payload[:4] == b"DSY4", payload[:4]
    off, recs, end = 13 + struct.unpack_from("<I", payload, 9)[0], [], len(payload)
    if payload[-4:] == b"DSIX":   # snapshot table footer: the u64 before the closing tag is where it starts
        end = struct.unpack_from("<Q", payload, len(payload) - 12)[0]
    while off < end:
        frame, n = struct.unpack_from("<IH", payload, off); off += 6 + 9   # + flags byte and u64 tick
        blocks = []
        for _ in range(n):
            nl = payload[off]; name = payload[off + 1:off + 1 + nl].decode(); off += 1 + nl
            kind, codec = payload[off], payload[off + 1]
            assert kind == 0 and codec == 0, (name, kind, codec)
            off += 2
            size, = struct.unpack_from("<I", payload, off); off += 12 + 4
            blocks.append((name, payload[off:off + size])); off += size
        recs.append((frame, blocks))
    return recs
