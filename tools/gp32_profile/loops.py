"""Join ARM_WAIT with interpreter observations, sorted by backward transfers."""
from pathlib import Path
import re
import sys


def main():
    app, profile = map(Path, sys.argv[1:])
    sites = {}
    for row in profile.read_text().splitlines():
        pc, mode, visits, taken, loads, stores, address, varied = row.split()
        sites[mode, int(pc, 16)] = (int(visits), int(taken), int(loads), int(stores), address, int(varied))

    rows = []
    for mode, branch, target, kind in re.findall(r"ARM_WAIT (\w+) (\w+) -> (\w+) (\w+)", app.read_text()):
        end = int(branch, 16)
        visits, taken = sites.get((mode, end), (0, 0))[:2]
        # The interval may include alternate paths. Never infer purity from it.
        body = [s for (isa, pc), s in sites.items() if mode == isa and int(target, 16) <= pc <= end]
        reads = sorted({s[4] + ("+" if s[5] else "") for s in body if s[2]})
        writes = sum(bool(s[3]) for s in body)
        if kind == "unclassified":
            if not taken:
                kind = "inactive"
            elif writes:
                kind = "stores"
            elif not reads:
                kind = "registers"
            elif any(a.endswith("+") for a in reads):
                kind = "varying"
            else:
                kind = "fixed"
        rows.append((taken, visits, mode, branch, target, kind, writes, ",".join(reads) or "-"))
    if not rows:
        raise ValueError("no ARM_WAIT entries")
    print("taken visits mode branch target class store_sites read_addresses")
    for row in sorted(rows, reverse=True):
        print(*row)


if __name__ == "__main__":
    main()
