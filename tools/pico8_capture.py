"""Build and run a DSY4 producer from a generated desktop project or femto8."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools/pico8"

def build(folder, project, femto, lib, *, profile=False, gc_stress=False, opaque_frames=False,
          frame_wrapper=None, instructions=False, phases=False):
    exe = folder / "capture"
    cmd = ["cc", "-O0" if femto else "-O2", "-std=gnu11", "-I", ROOT / "desync/include",
           "-I", project / "host", TOOLS / "capture.c"]
    if frame_wrapper:
        cmd.extend(["-Wl,--wrap=dp_dsy_frame", frame_wrapper])
    if femto:
        src = femto / "src"
        cmd.extend(["-DFEMTO_REFERENCE", "-DLUA_USE_POSIX", "-Wl,--wrap=p8_flip"])
        for sub in ("", "lua", "data", "lodepng", "lexaloffle"):
            cmd.extend(["-I", src / sub])
            cmd.extend(p for p in sorted((src / sub).glob("*.c")) if p.name != "main.c")
        cmd.extend(subprocess.check_output(["pkg-config", "--cflags", "--libs", "sdl2"],
                                           text=True).split())
    else:
        src = project / "src"
        gen = (src / "p8_gen.c").read_text()
        if "P8_CAPTURE_IDENTITIES" not in gen:
            raise ValueError("regenerate this project with a p8c that emits capture identities")
        cmd.extend(["-I", TOOLS])
        unit = folder / "functions.c"
        main = src / "p8main.c"
        if phases:
            cmd.append("-DP8_COUNT_PHASES")
            instructions = True
            code = main.read_text()
            # Close interrupted callbacks before boot() on a run() longjmp.
            for anchor, replacement in (
                ("call_cb(p8_fps == 60 ? p8_cb_update60 : p8_cb_update);",
                 "phase_begin(1); {} phase_end();"),
                ("call_cb(p8_cb_draw);", "phase_begin(2); {} phase_end();"),
                ("if (setjmp(restart_point)) {", "{} phase_end();"),
            ):
                if code.count(anchor) != 1:
                    raise ValueError(f"unexpected p8main.c at {anchor}")
                code = code.replace(anchor, replacement.format(anchor))
            main = folder / "phases.c"
            main.write_text("void phase_begin(int); void phase_end(void);\n" + code)
        if instructions:
            cmd.append("-DP8_COUNT_INSTRUCTIONS")
        if gc_stress:
            cmd.append("-DP8_GC_STRESS")
        if opaque_frames:
            cmd.append("-DP8_CAPTURE_OPAQUE_FRAMES")
        if profile and "p8_paths[]" not in gen:
            raise ValueError("regenerate this project with a p8c that emits p8_paths")
        if profile:
            cmd.append("-DP8_PROFILE_SITES")
        unit.write_text('#include "p8rt.h"\n#include "identities.h"\n'
                        '#define P8_CAPTURE_IDENTITIES\n#include "p8_gen.c"\n')
        if profile:
            with unit.open("a") as out:
                out.write(r'''
#include <stdio.h>
#include <stdlib.h>
_Static_assert(sizeof p8_paths / sizeof *p8_paths == sizeof p8_sites / sizeof *p8_sites, "site count");
static void print_calls(const P8SiteStats *stats) {
    fprintf(stderr, " %llu %llu %llu %llu", stats->direct_lua, stats->indirect_lua,
            stats->direct_native, stats->indirect_native);
}
static void print_memory(const char *scope, size_t index, const P8SiteStats *stats) {
    if (stats->gc_periodic || stats->gc_pressure || stats->gc_stress)
        fprintf(stderr, "GC %s %zu %llu %llu %llu\n", scope, index,
                stats->gc_periodic, stats->gc_pressure, stats->gc_stress);
    for (int kind = K_STR; kind <= K_CHARS; ++kind) {
        const P8AllocationStats *a = &stats->allocations[kind - K_STR];
        if (a->count)
            fprintf(stderr, "ALLOC %s %zu %d %llu %llu\n", scope, index, kind, a->count, a->bytes);
    }
}
__attribute__((destructor)) static void report_sites(void) {
    fprintf(stderr, "GC_COUNT %u\n", (unsigned)p8_gc_count);
    print_memory("total", 0, &p8_total);
    print_memory("outside", 0, &p8_outside);
    fprintf(stderr, "TOTAL %llu %llu %llu %llu %d\n", p8_total.lookups,
            p8_total.collisions, p8_outside.lookups, p8_outside.collisions,
            p8_current_site == &p8_outside);
    fprintf(stderr, "CALLS");
    print_calls(&p8_total);
    print_calls(&p8_outside);
    fputc('\n', stderr);
    for (size_t i = 0; i < sizeof p8_sites / sizeof *p8_sites; i++) {
        print_memory("site", i, &p8_site_stats[i]);
        // Fused sites commit visits only after every guard succeeds.
        const unsigned long long fast = p8_routes[i].fused + p8_routes[i].native;
        if (fast > p8_hits[i] || p8_routes[i].native_fail > p8_hits[i] - fast) abort();
        if (p8_paths[i])
            fprintf(stderr, "PATH %zu %s %llu\n", i, p8_paths[i], p8_hits[i] - fast);
        if (fast || p8_routes[i].field_fail || p8_routes[i].type_fail ||
            p8_routes[i].native_fail || p8_routes[i].skipped)
            fprintf(stderr, "ROUTE %zu %llu %llu %llu %llu %llu %llu\n", i,
                    p8_routes[i].fused, p8_routes[i].field_fail, p8_routes[i].type_fail,
                    p8_routes[i].native, p8_routes[i].native_fail, p8_routes[i].skipped);
        const struct P8Site *s = p8_sites + i;
        fprintf(stderr, "SITE %s %d %d %s %d %llu %llu %llu", s->function, s->proto,
                s->pc, s->opcode, s->line, p8_hits[i],
                p8_site_stats[i].lookups, p8_site_stats[i].collisions);
        print_calls(&p8_site_stats[i]);
        fputc('\n', stderr);
    }
}
''')
        cmd.extend(["-DP8_HEAP_BYTES=65536", "-DP8_STACK_VALS=4096", "-I", src, unit])
        cmd.extend([src / "p8gfx.c", src / "p8lib.c", main, src / "p8_audio.c", src / "p8_cart.c"])
    subprocess.run([*cmd, lib, "-lzstd", "-pthread", "-lm", "-o", exe], check=True)
    return exe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--cart", type=Path)
    parser.add_argument("--profile", action="store_true", help="report native site counters on stderr")
    parser.add_argument("--femto", type=Path)
    parser.add_argument("--frames", type=int, default=600)
    parser.add_argument("--restore-at", type=int, default=0)
    parser.add_argument("--gc-interval", type=int, default=None,
                        help="native periodic collection interval (default 10, 0 disables periodic GC)")
    parser.add_argument("--input", default="")
    parser.add_argument("--lib", type=Path, default=ROOT / "build/desync/libdsy4.a")
    args = parser.parse_args()
    if args.profile and args.femto:
        parser.error("--profile requires a native capture")
    if args.gc_interval is not None and (args.femto or not 0 <= args.gc_interval < 2**32):
        parser.error("--gc-interval requires a native capture and an unsigned 32-bit interval")
    if args.femto and (not args.cart or args.restore_at):
        parser.error("--femto requires --cart and does not support --restore-at")
    if not 0 <= args.restore_at < args.frames < 2**32:
        parser.error("require 0 <= restore-at < frames < 2^32")
    if args.input and not re.fullmatch(r"\d+:\d+:\d+(,\d+:\d+:\d+)*", args.input):
        parser.error("input must be frame:buttons:length triples")
    with tempfile.TemporaryDirectory() as tmp:
        exe = build(Path(tmp), args.project, args.femto, args.lib, profile=args.profile)
        subprocess.run([exe, args.cart or "-", args.out, str(args.frames), args.input,
                        str(args.restore_at), *([] if args.gc_interval is None else [str(args.gc_interval)])],
                       check=True)


if __name__ == "__main__":
    main()
