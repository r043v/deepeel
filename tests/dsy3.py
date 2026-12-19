"""Minimal DSY3/DSY4 reader for the tests: only streams written with DEEPEEL_DSY_SNAP=1 DEEPEEL_DSY_COMPRESS=0
(every record complete, every block kind 0).  Returns [(frame, [(name, bytes), ...]), ...]."""
import struct

ENV = {"DEEPEEL_DSY_SNAP": "1", "DEEPEEL_DSY_COMPRESS": "0"}


def read(payload):
    assert payload[:4] in (b"DSY3", b"DSY4"), payload[:4]
    v4 = payload[:4] == b"DSY4"
    # DSY3: magic, aligned byte, u32 interval.  DSY4: the same, then u32 meta length and the meta text.
    off, recs = (13 + struct.unpack_from("<I", payload, 9)[0] if v4 else 9), []
    end = len(payload)
    if payload[-4:] == b"DSIX":   # snapshot table footer: the u64 before the closing tag is where it starts
        end = struct.unpack_from("<Q", payload, len(payload) - 12)[0]
    while off < end:
        frame, n = struct.unpack_from("<IH", payload, off); off += 6
        if v4: off += 9   # flags byte and u64 tick
        blocks = []
        for _ in range(n):
            nl = payload[off]; name = payload[off + 1:off + 1 + nl].decode(); off += 1 + nl
            kind = payload[off]; off += 1
            if v4:   # kind, codec, u32 len, u64 hash; a raw full block then carries its u32 payload size
                codec = payload[off]; off += 1
                assert kind == 0 and codec == 0, (name, kind, codec)
                size, = struct.unpack_from("<I", payload, off); off += 12 + 4
            else:
                assert kind == 0, (name, kind)
                size, = struct.unpack_from("<I", payload, off); off += 4
            blocks.append((name, payload[off:off + size])); off += size
        recs.append((frame, blocks))
    return recs
