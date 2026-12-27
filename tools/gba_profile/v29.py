"""V29: instrument the software frame conversion in gba_play.c.

instrument PROJECT adds timing around the BGR555-to-XRGB1555 conversion loop and
around the whole software frame.  analyze LOGS prints medians after warmup.
"""
import argparse
from pathlib import Path
from statistics import median


def change(path, old, new):
    path = Path(path)
    text = path.read_text()
    assert text.count(old) == 1, (path, old, text.count(old))
    path.write_text(text.replace(old, new))


def instrument(project):
    project = Path(project)
    play = project / "gba/runtime/gba_play.c"
    change(play, '#include "gba_play.h"\n#include "pc_frontend.h"\n#include <stddef.h>\n#include <string.h>',
           '#include "gba_play.h"\n#include "pc_frontend.h"\n#include <stddef.h>\n#include <stdio.h>\n#include <string.h>\n#include <time.h>')
    change(play, 'static GbaBus *machine;', '''static double ns(clockid_t id) {
    struct timespec t;
    clock_gettime(id, &t);
    return t.tv_sec * 1e9 + t.tv_nsec;
}
static GbaBus *machine;''')
    change(play, '        pc_frontend_poll(&pc, 1);',
           '        double frame_start = ns(CLOCK_MONOTONIC), frame_cpu = ns(CLOCK_THREAD_CPUTIME_ID);\n        pc_frontend_poll(&pc, 1);')
    change(play, '''        if (!on_gpu) {
            for (unsigned y = 0; y < 160; ++y)
                for (unsigned x = 0; x < 240; ++x) {
                    unsigned c = g->pixels[y][x];
                    picture[y][x] = (uint16_t)((c & 31) << 10 | (c & 0x3e0) | (c >> 10 & 31));
                }
            ok = pc_frontend_present_as(&pc, picture, PC_PIX_XRGB1555, 240, 160, 240);
        }''', '''        double convert = 0, present = 0;
        if (!on_gpu) {
            double begin = ns(CLOCK_THREAD_CPUTIME_ID);
            for (unsigned y = 0; y < 160; ++y)
                for (unsigned x = 0; x < 240; ++x) {
                    unsigned c = g->pixels[y][x];
                    picture[y][x] = (uint16_t)((c & 31) << 10 | (c & 0x3e0) | (c >> 10 & 31));
                }
            convert = ns(CLOCK_THREAD_CPUTIME_ID) - begin;
            begin = ns(CLOCK_THREAD_CPUTIME_ID);
            ok = pc_frontend_present_as(&pc, picture, PC_PIX_XRGB1555, 240, 160, 240);
            present = ns(CLOCK_THREAD_CPUTIME_ID) - begin;
        }
        fprintf(stdout, "%lu %llu %.3f %.3f %.3f %.3f\\n", frame,
                (unsigned long long)g->steps, convert / 1000.0, present / 1000.0,
                (ns(CLOCK_THREAD_CPUTIME_ID) - frame_cpu) / 1000.0,
                (ns(CLOCK_MONOTONIC) - frame_start) / 1000.0);
        pc.fast = 1;''')
    change(play, '        due += tick;', '        due += tick;')


def analyze(paths, warmup):
    names = ("convert", "present", "frame_cpu", "frame_wall")
    for path in paths:
        rows = []
        for line in Path(path).read_text().splitlines():
            fields = line.split()
            if len(fields) != 6 or not fields[0].isdigit():
                continue
            row = list(map(float, fields))
            if int(row[0]) >= warmup:
                rows.append(row)
        med = [median(r[i + 2] for r in rows) for i in range(4)]
        print(Path(path).name, len(rows), *(f"{v:.3f}" for v in med))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("instrument")
    p.add_argument("project", type=Path)
    a = sub.add_parser("analyze")
    a.add_argument("logs", nargs="+", type=Path)
    a.add_argument("--warmup", type=int, default=60)
    args = parser.parse_args()
    if args.command == "instrument":
        instrument(args.project)
    else:
        analyze(args.logs, args.warmup)


if __name__ == "__main__":
    main()
