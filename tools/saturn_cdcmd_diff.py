#!/usr/bin/env python3
"""Match Saturn CD commands between a deepeel DEEPEEL_SAT_CDCMD log and a Saturnus REF_CDLOG log.

Commands are reconstructed from the four CR1..CR4 writes and matched by their full argument
tuple (opcode, CR2, CR3, CR4), not by occurrence index: the two emulators do not issue the same
number of commands, so index pairing mixes different selectors.  For every tuple, the first
occurrence in each log is paired; the tool reports the count of matched/unmatched commands and the
distribution of the absolute time delta (deepeel clock - reference frame*478660+t).
"""
import re, sys, statistics

FRAME_CYCLES = 478660

def load_deepeel(path):
    regs = {}
    out = []
    pat = re.compile(r'cdcmd f=(\d+) phase=(\d+) reg=([0-9a-f]+) v=([0-9a-f]+)')
    for line in open(path, errors='replace'):
        m = pat.match(line)
        if not m: continue
        f, ph, reg, v = int(m.group(1)), int(m.group(2)), int(m.group(3), 16), int(m.group(4), 16)
        if reg not in (0x18, 0x1c, 0x20, 0x24): continue
        regs[reg] = v
        if reg == 0x24:
            out.append((f * FRAME_CYCLES + ph, (regs[0x18], regs[0x1c], regs[0x20], regs[0x24])))
    return out

def load_reference(path):
    regs = {}
    out = []
    pat = re.compile(r'cdw f=(\d+) of=([0-9a-f]+) v=([0-9a-f]+) .* t=(\d+)')
    for line in open(path, errors='replace'):
        m = pat.match(line)
        if not m: continue
        f, of, v, t = int(m.group(1)), int(m.group(2), 16), int(m.group(3), 16), int(m.group(4))
        if of not in (6, 7, 8, 9): continue
        regs[of] = v
        if of == 9:
            out.append((f * FRAME_CYCLES + t, (regs[6], regs[7], regs[8], regs[9])))
    return out

def main():
    if len(sys.argv) != 3:
        print(__doc__); return 2
    d = load_deepeel(sys.argv[1]); r = load_reference(sys.argv[2])
    # The argument tuple is not unique over a long replay: match each deepeel command with the
    # nearest reference command carrying the same tuple within a small window, not the first one.
    import bisect
    index = {}
    for t, key in r: index.setdefault(key, []).append(t)
    for v in index.values(): v.sort()
    matched = []
    max_delta = 3 * FRAME_CYCLES
    for t, key in d:
        times = index.get(key)
        if not times: continue
        i = bisect.bisect_left(times, t)
        best = None
        for j in (i - 1, i, i + 1):
            if 0 <= j < len(times) and (best is None or abs(times[j] - t) < abs(best - t)):
                best = times[j]
        if best is not None and abs(best - t) <= max_delta:
            matched.append((t, best, key))
    deltas = [dt - rt for dt, rt, _ in matched]
    print(f"deepeel commands: {len(d)}   reference commands: {len(r)}")
    print(f"matched by (op,CR2,CR3,CR4) within 3 frames: {len(matched)}   unmatched deepeel: {len(d)-len(matched)}")
    if deltas:
        print(f"delta (deepeel - reference) median {statistics.median(deltas):.0f} cycles, "
              f"min {min(deltas)}, max {max(deltas)}")
    byop = {}
    for dt, rt, key in matched:
        byop.setdefault(key[0] >> 8, []).append(dt - rt)
    for op in sorted(byop):
        v = byop[op]
        print(f"  op 0x{op:02x}: n={len(v)} median={statistics.median(v):.0f} min={min(v)} max={max(v)}")
    # Command populations: a large count difference is a behavioural divergence, not timing.
    import collections
    dc = collections.Counter(k[0] >> 8 for _, k in d)
    rc = collections.Counter(k[0] >> 8 for _, k in r)
    print("opcode populations (deepeel - reference):")
    for op in sorted(set(dc) | set(rc)):
        if dc[op] != rc[op]:
            print(f"  op 0x{op:02x}: deepeel {dc[op]:6d}  reference {rc[op]:6d}  diff {dc[op]-rc[op]:+d}")
    return 0

if __name__ == '__main__':
    sys.exit(main())
