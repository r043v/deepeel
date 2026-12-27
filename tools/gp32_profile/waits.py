"""Instrument a private copy of GP32 or GBA event-mode AOT sources."""
from pathlib import Path
import re
import sys


def main():
    source, dest = map(Path, sys.argv[1:])
    dest.mkdir(exist_ok=False)
    stem = "app" if (source / "app.c").exists() else "game"
    program = (source / f"{stem}.c").read_text()
    sites = re.findall(r"ARM_WAIT (\w+) (\w+) -> (\w+) (stable|paired) ", program)
    header = """
    #ifndef M0_ARM_EVENT_WAIT
    #error Compile wait probes with M0_ARM_EVENT_WAIT
    #endif
    struct Probe { unsigned long long calls, unavailable, advances; unsigned addr[2], changed; };
    extern struct Probe probes[];
    """
    seen = set()
    for part in sorted(source.glob(f"{stem}.part*.c")):
        code = part.read_text()
        for i, (_, branch, target, kind) in enumerate(sites):
            label = f"near_{target}:" if f"near_{target}:" in code else f"at_{target}:"
            if label not in code:
                continue
            start = code.index(label)
            end = code.find("\n    case ", start)
            if end < 0:
                end = len(code)
            body = code[start:end]
            reads = re.findall(r"(?:poll_clocks\(cpu, run, |gba_poll_cost\(g, \w+, )([^,]+),", body)
            if len(reads) != (2 if kind == "paired" else 1):
                raise ValueError(target)
            guard = "cost" if "gba_poll_cost" in body else "span"
            marker = f"while ({guard} &&"
            if kind == "paired":
                marker = "if (span &&"
            lines = [f"struct Probe *probe = &probes[{i}];"]
            for n, addr in enumerate(reads):
                lines.append(f"if (probe->calls && probe->addr[{n}] != ({addr})) probe->changed = 1;")
                lines.append(f"probe->addr[{n}] = {addr};")
            lines.extend(["++probe->calls;", f"probe->unavailable += !{guard};"])
            if "run->wait_span = span;" in body:
                native = "if (span && run->left >="
                body = body.replace(native, "\n".join(lines) + "\n" + native)
                body = body.replace("run->wait_span = span;", "run->wait_span = span; ++probe->advances;")
            if body.count(marker) != 1:
                raise ValueError(branch)
            body = body.replace(marker, "\n".join(lines) + "\n" + marker)
            if kind == "paired":
                advance = "if (laps) {"
                body = body.replace(advance, advance + " ++probe->advances;")
            else:
                advance = "#ifdef M0_ARM_EVENT_WAIT"
                count = "window >= cost" if guard == "span" else "1"
                prefix = "unsigned window = " if guard == "span" else advance
                pos = body.index(";", body.index(prefix)) + 1
                body = body[:pos] + f"\n probe->advances += {count};" + body[pos:]
            if "probe->advances" not in body or i in seen:
                raise ValueError(target)
            seen.add(i)
            code = code[:start] + body + code[end:]
        (dest / part.name).write_text(header + code)
    if not sites or len(seen) != len(sites):
        raise ValueError("missing wait sites")
    with (dest / f"{stem}.c").open("w") as out:
        out.write(program + header + "\n#include <stdio.h>\n")
        print(f"struct Probe probes[{len(sites)}];", file=out)
        print("__attribute__((destructor)) static void report_probes(void) {", file=out)
        for i, (_, branch, _, _) in enumerate(sites):
            print(f'{{struct Probe p = probes[{i}]; fprintf(stderr, "{branch} calls=%llu unavailable=%llu advances=%llu last=%08x,%08x changed=%u\\n", p.calls, p.unavailable, p.advances, p.addr[0], p.addr[1], p.changed);}}', file=out)
        print("}", file=out)


if __name__ == "__main__":
    main()
