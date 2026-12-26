"""Add counters to a private copy of the C++ emitter output."""
from pathlib import Path
import re
import sys

source = Path(sys.argv[1])
names = {}


def counter(match):
    name = match[1] + "_" + match[2]
    index = names.setdefault(name, len(names))
    return f"++generic_count[{index}]; " + match[0]


for part in sorted(source.glob("app.part*.c")):
    code = re.sub(r"return gp32_(arm|thumb)\(cpu, 0x([0-9a-f]+)u, pc\);", counter, part.read_text())
    Path(part.name).write_text("extern unsigned long long generic_count[];\n" + code)

with Path("app.c").open("w") as out:
    code = (source / "app.c").read_text()
    hook = "void m0_gp32_missed(uint32_t pc, bool is_thumb, unsigned reason)\n{"
    if code.count(hook) != 1:
        raise ValueError("GP32 miss hook not found")
    # Keep every PC, including aliases and firmware outside the SDRAM map.
    out.write(code.replace(hook, hook + r"""
    static FILE *trace;
    if (!trace) trace = fopen("fallback.bin", "wb");
    uint32_t record[] = {pc, reason * 2 + is_thumb};
    if (!trace || fwrite(record, sizeof record, 1, trace) != 1) abort();
"""))
    print('#include <stdio.h>', file=out)
    print(f'unsigned long long generic_count[{max(1, len(names))}];', file=out)
    print('static const char *names[] = {', file=out)
    for name in names:
        print(f'"{name}",', file=out)
    print('NULL};', file=out)
    print(r"""
__attribute__((destructor)) static void report_counts(void) {
    for (unsigned i = 0; names[i]; ++i)
        if (generic_count[i]) printf("%llu %s\n", generic_count[i], names[i]);
}""", file=out)
