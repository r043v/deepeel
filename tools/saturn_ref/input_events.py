"""At each write of a result word, emit the last values written to its input words, for desync evdiff."""
import argparse
import re
import sys

WRITE = re.compile(r"ww f=(\d+) A=(\w+) w4 v=(\w+) pc=(\w+)\b")


def convert(lines, out, target, inputs, pc=None, first=0, last=1 << 32):
    state = {}
    count = 0
    for line in lines:
        if not line.startswith("ww "):
            continue
        match = WRITE.match(line)
        if not match:
            raise ValueError(f"Expected longword writes: {line}")
        frame, addr, value, writer = match.groups()
        frame, addr, value = int(frame), int(addr, 16), int(value, 16)
        if addr != target:
            state[addr] = value, writer
            continue
        if not first <= frame <= last or (pc is not None and int(writer, 16) != pc):
            continue
        for x, word in enumerate(inputs):
            if word not in state:
                raise ValueError(f"No write seen to input {word:08x} before frame {frame}")
            v, from_pc = state[word]
            print(f"ev f={frame} t={frame} x={x} k=input pc={from_pc} a={word:x} b=4 v={v:x}", file=out)
        print(f"ev f={frame} t={frame} x={len(inputs)} k=result pc={writer} a={addr:x} b=4 v={value:x}", file=out)
        count += 1
    if not count:
        raise ValueError("No write to the result word")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=argparse.FileType())
    parser.add_argument("target", type=lambda s: int(s, 16))
    parser.add_argument("inputs", nargs="+", type=lambda s: int(s, 16))
    parser.add_argument("--pc", type=lambda s: int(s, 16), help="only the writes of the result by this PC")
    parser.add_argument("--first", type=int, default=0)
    parser.add_argument("--last", type=int, default=1 << 32)
    a = parser.parse_args()
    convert(a.log, sys.stdout, a.target, a.inputs, a.pc, a.first, a.last)
