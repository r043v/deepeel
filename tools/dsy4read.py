"""dsy4read.py: read a DSY4 capture (desync/docs/DSY4.fr.md) and rebuild every record: frames(path) -> (frame, {domain: bytes}).

Full blocks, 256-byte XOR page deltas and unchanged blocks are all rebuilt; zstd blocks need Python >= 3.14, the `zstandard` module or the system libzstd.
A domain missing from a record keeps the image of the previous one.
"""
import struct

try:
    from compression import zstd as _zstd
    _unzstd = _zstd.decompress
except ImportError:
    try:
        import zstandard as _z
        _unzstd = lambda b: _z.ZstdDecompressor().decompress(b)
    except ImportError:
        _unzstd = None


def _system_zstd():
    """One-shot decompression through the system libzstd, or None without it."""
    import ctypes
    import ctypes.util
    try:
        lib = ctypes.CDLL(ctypes.util.find_library("zstd") or "libzstd.so.1")
    except OSError:
        return None
    lib.ZSTD_getFrameContentSize.restype = ctypes.c_ulonglong
    lib.ZSTD_getFrameContentSize.argtypes = [ctypes.c_char_p, ctypes.c_size_t]
    lib.ZSTD_decompress.restype = ctypes.c_size_t
    lib.ZSTD_decompress.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_char_p, ctypes.c_size_t]

    def decompress(data):
        size = lib.ZSTD_getFrameContentSize(data, len(data))
        if size >= 2 ** 64 - 2:  # unknown size or not a zstd frame
            raise ValueError("zstd block without a content size")
        out = ctypes.create_string_buffer(size or 1)
        if lib.ZSTD_decompress(out, size, data, len(data)) != size:
            raise ValueError("corrupt zstd block")
        return out.raw[:size]

    return decompress


if _unzstd is None:
    _unzstd = _system_zstd()

PAGE = 256


def header(payload):
    if payload[:4] != b"DSY4":
        raise ValueError("expected a DSY4 capture")
    aligned, interval, mlen = struct.unpack_from("<BII", payload, 4)
    return aligned, interval, payload[13:13 + mlen].decode("utf-8", "replace"), 13 + mlen


def frames(path, aligned=None):
    """Yield (frame, {name: bytes}); `aligned` True/False refuses a capture of the other kind."""
    with open(path, "rb") as f:
        d = f.read()
    al, _, _, off = header(d)
    if aligned is not None and bool(al) != bool(aligned):
        raise ValueError("unexpected capture alignment (aligned=%d)" % al)
    end = len(d)
    if d[-4:] == b"DSIX":   # snapshot table footer: the u64 before the closing tag is where it starts
        end = struct.unpack_from("<Q", d, len(d) - 12)[0]
    base = {}
    while off < end:
        frame, n = struct.unpack_from("<IH", d, off); off += 6 + 9   # + flags byte and u64 tick
        for _ in range(n):
            nl = d[off]; name = d[off + 1:off + 1 + nl].decode("ascii"); off += 1 + nl
            kind, codec, length = d[off], d[off + 1], struct.unpack_from("<I", d, off + 2)[0]; off += 2 + 4 + 8   # + the 64-bit hash
            if kind == 2:
                continue   # unchanged: the image stays
            plen = struct.unpack_from("<I", d, off)[0]; off += 4
            clen = plen
            if codec:
                clen = struct.unpack_from("<I", d, off)[0]; off += 4
            raw = d[off:off + clen]; off += clen
            if codec:
                if _unzstd is None:
                    raise RuntimeError("zstd blocks need Python 3.14, the zstandard module or libzstd")
                raw = _unzstd(raw)
            if kind == 0:
                base[name] = bytearray(raw)
            else:
                img = base.get(name)
                if img is None or len(img) != length:
                    raise ValueError("page delta without a base block in %s" % name)
                np_ = (length + PAGE - 1) // PAGE; bm = (np_ + 7) // 8; at = bm
                for p in range(np_):
                    if raw[p >> 3] >> (p & 7) & 1:
                        o = p * PAGE; m = min(PAGE, length - o)
                        for x in range(m):
                            img[o + x] ^= raw[at + x]
                        at += m
        yield frame, {k: bytes(v) for k, v in base.items()}
