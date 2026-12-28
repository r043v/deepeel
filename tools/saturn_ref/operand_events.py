"""Pair operand events with the last observed store for desync evdiff."""
import argparse
import re
import sys

WATCH = re.compile(r"ww f=(\d+) A=(\w+) w(\d+) v=(\w+) pc=(\w+) pr=(\w+)")
EVENT = re.compile(r"ev f=(\d+) t=\d+ x=0 k=(store|operand|reg[0-9]+) pc=(\w+) a=(\w+) b=(\w+) v=(\w+)(?: pr=(\w+))?")


def convert(lines, out, address, first, last, high=False, age=False, subtract=None, pc_adjust=0, previous_via=None):
    previous = None
    if previous_via and high:
        raise ValueError("Previous store requires full words")
    source = None
    ranks = {}
    registers = {}
    count = 0
    for line in lines:
        if match := WATCH.match(line):
            frame, addr, width, value, pc, pr = match.groups()
            kind = "store"
        elif match := EVENT.match(line):
            frame, kind, pc, addr, width, value, pr = match.groups()
        else:
            continue
        frame, addr, value = int(frame), int(addr, 16), int(value, 16)
        if frame > last or not address <= addr < address + 4:
            continue
        if high and addr >= address + 2:
            continue
        if kind == "store":
            if addr != address or (width != "4" and not (high and width == "2")):
                raise ValueError(f"Partial store: {line}")
            if high and width == "4":
                value >>= 16
            if previous_via and source:
                previous = source, registers, ranks[key]
            key = frame, pr
            ranks[key] = ranks.get(key, 0) + 1
            source = frame, pc, pr, value
            registers = {}
        elif kind.startswith("reg"):
            if not source or frame != source[0] or addr != address:
                raise ValueError(f"Orphan register: {line}")
            registers[kind] = value
        elif frame >= first and addr == address:
            if high:
                value >>= 16
            if source is None or source[0] > frame or source[3] != value:
                raise ValueError(f"No matching last store: {line}")
            selected, snapshot, rank = source, registers, ranks[key]
            if previous_via:
                if not previous or previous_via not in registers:
                    raise ValueError("Missing previous store or input register")
                selected, snapshot, rank = previous
                value = registers[previous_via]
                if selected[3] != value:
                    raise ValueError(f"Previous store does not match {previous_via}: {line}")
            written, writer, caller, _ = selected
            if pc_adjust:
                writer = f"{(int(writer, 16) + pc_adjust) & 0xffffffff:x}"
            print(f"ev f={frame} t={written} x=0 k=producer pc={writer} a={addr:x} b={width} v={value:x}", file=out)
            if age:
                print(f"ev f={frame} t={frame} x=0 k=age pc=0 a={addr:x} b={width} v={frame-written:x}", file=out)
            if subtract is not None:
                if high or subtract not in snapshot:
                    raise ValueError("Subtraction requires a full store and the selected register")
                delta = (value - snapshot[subtract]) & 0xffffffff
                print(f"ev f={frame} t={written} x=0 k=delta pc={writer} a={addr:x} b={width} v={delta:x}", file=out)
            if caller:
                print(f"ev f={frame} t={written} x=0 k=caller pc={caller} a={addr:x} b={width} v={value:x}", file=out)
            if snapshot:
                print(f"ev f={frame} t={written} x=0 k=rank pc={caller or 0} a={addr:x} b={width} v={rank:x}", file=out)
            for name, reg in snapshot.items():
                print(f"ev f={frame} t={written} x=0 k={name} pc={caller or 0} a={addr:x} b={width} v={reg:x}", file=out)
            count += 1
    if not count:
        raise ValueError("No matching operands")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=argparse.FileType())
    parser.add_argument("address", type=lambda x: int(x, 16))
    parser.add_argument("first", type=int)
    parser.add_argument("last", type=int)
    parser.add_argument("--high", action="store_true", help="follow only the high half of a big-endian word")
    parser.add_argument("--previous-via", metavar="REG", help="follow the preceding full store matching this input register")
    parser.add_argument("--age", action="store_true", help="emit elapsed frames since the store")
    parser.add_argument("--subtract", metavar="REG", help="emit store minus register, modulo 2^32")
    parser.add_argument("--pc-adjust", type=int, default=0, help="byte adjustment for the store PC")
    args = parser.parse_args()
    convert(args.log, sys.stdout, args.address, args.first, args.last, args.high, args.age,
            args.subtract, args.pc_adjust, args.previous_via)
