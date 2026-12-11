"""Minimal DSY3 reader for the tests: only streams written with DEEPEEL_DSY_SNAP=1 DEEPEEL_DSY_COMPRESS=0
(every record complete, every block kind 0).  Returns [(frame, [(name, bytes), ...]), ...]."""
import struct

ENV = {"DEEPEEL_DSY_SNAP": "1", "DEEPEEL_DSY_COMPRESS": "0"}


def read(payload):
    assert payload[:4] == b"DSY3", payload[:4]
    off, recs = 9, []   # magic, aligned byte, u32 interval
    end = len(payload)
    if payload[-4:] == b"DSIX":   # snapshot table footer: the u64 before the closing tag is where it starts
        end = struct.unpack_from("<Q", payload, len(payload) - 12)[0]
    while off < end:
        frame, n = struct.unpack_from("<IH", payload, off); off += 6
        blocks = []
        for _ in range(n):
            nl = payload[off]; name = payload[off + 1:off + 1 + nl].decode(); off += 1 + nl
            kind = payload[off]; off += 1
            assert kind == 0, (name, kind)
            size, = struct.unpack_from("<I", payload, off); off += 4
            blocks.append((name, payload[off:off + size])); off += size
        recs.append((frame, blocks))
    return recs
