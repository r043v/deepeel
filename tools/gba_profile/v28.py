"""Instrument a disposable GBA PC export for V28 and summarize paired logs.

instrument PROJECT adds per-frame wall, capture, GPU phase and patch counters to
the generated source. analyze ROOT reads ROOT/<scene>-p<N>-<mode>.log pairs.
"""
import argparse
from pathlib import Path
from statistics import median


def change(path, old, new, count=1):
    path = Path(path)
    text = path.read_text()
    assert text.count(old) == count, (path, old, text.count(old))
    path.write_text(text.replace(old, new))


def instrument(project):
    project = Path(project)
    play = project / "gba/runtime/gba_play.c"
    change(play, '#include "gba_play.h"\n#include "pc_frontend.h"\n#include <stddef.h>\n#include <string.h>',
           '#include "gba_play.h"\n#include "pc_frontend.h"\n#include <stddef.h>\n#include <stdio.h>\n#include <stdlib.h>\n#include <string.h>\n#include <time.h>')
    change(play, 'gba_capture_attach(&gba_capture);', 'attach_timed();', 3)
    change(play, 'static GbaBus *machine;', '''static GbaBus *machine;
static double ns(clockid_t id) {
    struct timespec t;
    clock_gettime(id, &t);
    return t.tv_sec * 1e9 + t.tv_nsec;
}
#ifdef M0BOY_PC_VULKAN
static double capture_ns;
static void (*capture_raw)(GbaBus *, unsigned);
static void timed_capture(GbaBus *g, unsigned y) {
    double start = ns(CLOCK_THREAD_CPUTIME_ID);
    capture_raw(g, y);
    capture_ns += ns(CLOCK_THREAD_CPUTIME_ID) - start;
}
static void attach_timed(void) {
    gba_capture_attach(&gba_capture);
    capture_raw = gba_video_capture_hook;
    gba_video_capture_hook = timed_capture;
}
#endif''')
    change(play, '        m0_vk_compositor_bgr555(pc.vk);\n        attach_timed();\n        gpu_on = 1;',
           '        m0_vk_compositor_bgr555(pc.vk);\n        if (!m0_vk_enable_timing(pc.vk, 1)) abort();\n        attach_timed();\n        gpu_on = 1;')
    change(play, '        pc_frontend_poll(&pc, 1);',
           '        double frame_start = ns(CLOCK_MONOTONIC), frame_cpu = ns(CLOCK_THREAD_CPUTIME_ID);\n        pc_frontend_poll(&pc, 1);')
    change(play, '        gba_run_frame(g);', '''        capture_ns = 0;
        gba_run_frame(g);
        double run_cpu = ns(CLOCK_THREAD_CPUTIME_ID);
        if (getenv("CHECK")) {
            fwrite(g->cpu.r, sizeof g->cpu.r, 1, stdout);
            fwrite(&g->cpu.cpsr, sizeof g->cpu.cpsr, 1, stdout);
            fwrite(&g->steps, sizeof g->steps, 1, stdout);
            fwrite(&g->pending, sizeof g->pending, 1, stdout);
            fwrite(&g->irq_at, sizeof g->irq_at, 1, stdout);
            fwrite(g->dma, sizeof g->dma, 1, stdout);
            fwrite(g->audio.out, sizeof *g->audio.out, g->audio.count, stdout);
            fwrite(g->pixels, sizeof g->pixels, 1, stdout);
        }
        unsigned bytes = 0, patches = 0;''')
    change(play, '            if (ready &&', '''            if (ready) {
                bytes = ready->used + (ready->end - ready->first) * ready->reg_words * 4u;
                patches = ready->patches;
            }
            if (ready &&''')
    change(play, '        due += tick;', '''        if (video && !strcmp(video, "vulkan") && !on_gpu) abort();
        double present_cpu = ns(CLOCK_THREAD_CPUTIME_ID), present_wall = ns(CLOCK_MONOTONIC);
        double gpu = 0, copy = 0, phases[2] = {0, 0}, finish = 0;
        unsigned copies = 0, barriers = 0, dispatches = 0;
        if (on_gpu) {
            copies = m0_vk_patch_copies(pc.vk);
            barriers = m0_vk_patch_barriers(pc.vk);
            dispatches = m0_vk_dispatches(pc.vk);
            if (getenv("CHECK")) {
                static uint32_t pic[38400];
                if (!m0_vk_read(pc.vk, pic)) abort();
                for (int i = 0; i < 38400; i++) {
                    unsigned c = g->pixels[i / 240][i % 240];
                    unsigned rgb = 0xff000000u | ((c & 31) << 19) | ((c & 992) << 6) | ((c >> 10 & 31) << 3);
                    if (pic[i] != rgb) {
                        fprintf(stderr, "frame %lu (%d,%d) %x vs %x\\n", frame, i % 240, i / 240, rgb, pic[i]);
                        abort();
                    }
                }
            } else {
                double f0 = ns(CLOCK_MONOTONIC);
                if (!m0_vk_finish_frame(pc.vk) || !m0_vk_times_us(pc.vk, &gpu, &copy, phases)) abort();
                finish = ns(CLOCK_MONOTONIC) - f0;
                fprintf(stdout, "%lu %llu %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %.3f %u %u %u %u %u\\n",
                        frame, (unsigned long long)g->steps, capture_ns / 1000.0,
                        (run_cpu - frame_cpu) / 1000.0, (present_cpu - run_cpu) / 1000.0,
                        (present_wall - frame_start) / 1000.0, gpu, copy, phases[0], phases[1],
                        finish / 1000.0, bytes, patches, copies, barriers, dispatches);
            }
        }
        pc.fast = 1;
        due += tick;''')
    ppu = project / "gba/runtime/gba_ppu.c"
    change(ppu, '#include "gba_core.h"', '#include <stdlib.h>\n#include "gba_core.h"')
    change(ppu, 'if (gba_video_capture_hook) gba_video_capture_hook(g, g->vcount);',
           '''if (gba_video_capture_hook) {
            gba_video_capture_hook(g, g->vcount);
            if (getenv("CHECK")) gba_draw_line(g);
        }''')


def load(path, warmup):
    rows = []
    for line in Path(path).read_text().splitlines():
        if not line or not line[0].isdigit():
            continue
        fields = line.split()
        if len(fields) != 16:
            raise ValueError((path, line))
        row = list(map(float, fields))
        if int(row[0]) >= warmup:
            rows.append(row)
    return rows


def analyze(root, warmup):
    root = Path(root)
    names = ("capture", "run_cpu", "present_cpu", "wall", "gpu", "copy", "before", "after", "finish",
             "bytes", "patches", "copies", "barriers", "dispatches")
    print("scene order pairs " + " ".join(names) + " cumul")
    for scene in sorted({p.name.split("-")[0] for p in root.glob("*-p*-*.log")}):
        pairs = sorted({int(p.name.split("-p")[1].split("-")[0]) for p in root.glob(f"{scene}-p*-*.log")})
        for order_name, selected in (("off_first", [p for p in pairs if p % 2]), ("on_first", [p for p in pairs if not p % 2]),
                                     ("all", pairs)):
            medians = []
            sums = []
            for p in selected:
                off = load(root / f"{scene}-p{p}-off.log", warmup)
                on = load(root / f"{scene}-p{p}-on.log", warmup)
                assert len(off) == len(on) and len(off) > 0, (scene, p)
                for a, b in zip(on, off):
                    assert a[0] == b[0] and a[1] == b[1]
                diffs = [[b[i] - a[i] for i, _ in enumerate(names, 2)] for a, b in zip(off, on)]
                medians.append([median(col) for col in zip(*diffs)])
                sums.append(median(d[3] + d[8] for d in diffs))
            merged = [median(col) for col in zip(*medians)]
            print(scene, order_name, len(selected), *(f"{v:.3f}" for v in merged), f"{median(sums):.3f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("instrument")
    p.add_argument("project", type=Path)
    a = sub.add_parser("analyze")
    a.add_argument("root", type=Path)
    a.add_argument("--warmup", type=int, default=60)
    args = parser.parse_args()
    if args.command == "instrument":
        instrument(args.project)
    else:
        analyze(args.root, args.warmup)


if __name__ == "__main__":
    main()
