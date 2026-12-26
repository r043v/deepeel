import struct, sys
import sys as _s, os as _o; _s.path.insert(0, _o.path.dirname(_o.path.abspath(__file__))); import dsy4
def w(path, tweak):
    plain = bytearray(b"DSY1")
    for fr in range(6):
        wram = bytearray(64); wram[0x10] = 0xAA
        if tweak and fr >= 4: wram[0x10] = 0xAB
        blocks = (("regs", bytes([fr] * 8)), ("wram", bytes(wram)))
        plain += struct.pack("<IH", fr, 2)
        for nm, d in blocks:
            plain += bytes([len(nm)]) + nm.encode() + struct.pack("<I", len(d)) + d
    open(path, "wb").write(dsy4.wrap(bytes(plain)))
w(sys.argv[1] + "/dsy_a.dsy", False); w(sys.argv[1] + "/dsy_b.dsy", True)
