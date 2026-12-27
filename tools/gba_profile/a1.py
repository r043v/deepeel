"""Instrument a disposable copy of the M1 generated GBA project."""
from pathlib import Path
import re
import sys

root = Path(sys.argv[1])
runtime = root / "gba/runtime"
game = root / "aot/game.c"
parts = sorted(game.parent.glob("game.part*.c"))
waits = re.findall(r"ARM_WAIT (\w+) (\w+) -> (\w+) (\w+)", game.read_text())
labels = []


def counter(label):
    labels.append(label)
    return f"profile[{len(labels)-1}]"


def replace_once(source, old, new):
    if source.count(old) != 1:
        raise ValueError(old)
    return source.replace(old, new)


changes = {}
core = runtime / "gba_core.h"
anchor = "#endif\n{\n    GbaBus *g = context;\n    uint32_t a = address"
changes[core] = """extern unsigned long long profile[], transfers[256][2];
""" + replace_once(core.read_text(), anchor, anchor.replace("    uint32_t a",
    "    ++transfers[address >> 24][!!(flags & A4_WRITE)];\n    uint32_t a"))

header = runtime / "gba_aot_code.h"
source = header.read_text()
start = source.index("GBA_INLINE int gba_cart_span")
end = source.index("GBA_SHARED int gba_rom_run", start)
span = source[start:end]
for reason in ["mgba", "full", "lead", "deadline"]:
    span = span.replace("return 0;", f"return ++{counter('reject '+reason)}, 0;", 1)
assert "return 0;" not in span
source = source[:start] + span + source[end:]
changes[header] = replace_once(source, "if (g->attention || !gba_cart_span",
    f"if (g->attention) return ++{counter('reject attention')}, 0;\n    if (!gba_cart_span")


def run(match):
    site, width, count = match.groups()
    key = f"{site} {width} {count}"
    return (f"++{counter('attempt '+key)};\n        " + match[0] +
            f" ++{counter('accepted '+key)};")


seen = 0
for part in parts:
    source = part.read_text()
    for isa, pc, target, kind in waits:
        case = f"case 0x{pc}u:"
        if case not in source:
            continue
        seen += 1
        start = source.index(case)
        end = source.index("case ", start + len(case))
        block = source[start:end]
        refill = f"gba_refill_at(g, 0x{target}u,"
        key = f"{kind} {isa} {pc}"
        block = replace_once(block, refill, f"++{counter('taken '+key)}; {refill}")
        test = "if (armv4t_pass("
        if test not in block:
            test = refill
        block = replace_once(block, test, f"++{counter('tested '+key)}; {test}")
        source = source[:start] + block + source[end:]
    source = re.sub(r"if \(gba_rom_run\(g, 0x(\w+)u, (\d), (\d+)\)\) \{", run, source)
    if "case 0x0809e36cu:" in source:
        read = "thumb_8808(cpu, 0x0809e36cu);"
        source = replace_once(source, read,
            f"++{counter('load total')};\n            "
            f"{counter('load bank0d')} += (cpu->r[1] >> 24) == 13;\n            " + read)
    for name in re.findall(r"^unsigned (region_\w+)\(", source, re.M):
        # The enum indexes three consecutive counters starting at AOT_LEAVE.
        base = len(labels)
        for reason in ("leave", "again", "miss"):
            counter(f"exit {reason} {name}")
        source = source.replace("    return result;",
            f"    ++profile[{base} + result];\n    {counter('steps '+name)} += steps;\n    return (result);", 1)
    assert "    return result;" not in source
    if "gba_poll_cost(" in source:
        for old, label, amount in [
            ("unsigned cost = gba_poll_cost", "poll calls", "1"),
            ("while (cost &&", "poll eligible", "!!cost"),
            ("steps += 4 * trips;", "poll trips", "trips")]:
            source = replace_once(source, old, f"{counter(label)} += {amount}; {old}")
    changes[part] = source

assert seen == len(waits) == 85
assert sum(s.count("gba_rom_run(") for p,s in changes.items() if p in parts) == sum(
    label.startswith("attempt ") for label in labels)
dispatch = "result = region ? region(g) : AOT_MISS;"
changes[game] = replace_once(game.read_text(), dispatch, dispatch + f"""
        if (!region) ++{counter('dispatch missing')};
        if (!region && g->hle && cpu->r[15] < 0x4000) ++{counter('dispatch bios')};
        if (result == AOT_LEAVE) {{
            if (g->attention & GBA_VBLANK) ++{counter('leave vblank')};
            else if (g->attention & GBA_HALT) ++{counter('leave halt')};
            else ++{counter('leave irq')};
        }}""")
names = ",\n".join(f'"{label}"' for label in labels)
changes[game] += """
unsigned long long profile[%d], transfers[256][2];
static const char *names[] = {
%s
};
__attribute__((destructor)) static void report_profile(void) {
    for (unsigned i = 0; i < sizeof names / sizeof *names; ++i)
        fprintf(stderr, "A1 %%s %%llu\\n", names[i], profile[i]);
    for (unsigned i = 0; i < 256; ++i)
        fprintf(stderr, "A1 memory %%02x %%llu %%llu\\n", i, transfers[i][0], transfers[i][1]);
}
""" % (len(labels), names)
for path, source in changes.items():
    path.write_text(source)
