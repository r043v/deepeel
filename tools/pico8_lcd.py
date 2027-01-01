"""Profile default-palette META DMA on gm0, validating each displayed image."""
import argparse
import csv
import os
from pathlib import Path
from statistics import median, mean
import subprocess
import tempfile

from pico8_baseline import ROOT, WORK

GM0 = ROOT.parent / "gm0"
NM = Path.home() / ".platformio/packages/toolchain-gccarmnoneeabi/bin/arm-none-eabi-nm"


def build(out):
    code = (GM0 / "gm0.c").read_text()
    for anchor, injection in (
        ("static void lcd_put_pixel(uint16_t p) {",
         '#include "lcd.h"\n{}\n    if (lcd_frame) {{ if (!lcd_pixels++) lcd_first = tickCount; lcd_last = tickCount; }}'),
        ("spiBeatAcc -= spiBeatTicks;",
         "{} if (lcd_frame) {{ lcd_wire_thirds += spiBeatTicks; lcd_bytes++; }}"),
        ("uint32_t pc = regs[15] - 2u;", "{} lcd_probe_pc(pc);"),
        ("if (sdl_init_all() != 0) return 1;\n    if (audioOk", "lcd_probe_init(); {}"),
    ):
        if code.count(anchor) != 1:
            raise ValueError(anchor)
        code = code.replace(anchor, injection.format(anchor))
    src = out / "probe.c"
    src.write_text(code)
    subprocess.run(["cc", "-O2", "-I", GM0, "-I", ROOT / "tools/pico8", "-I", ROOT / "desync/include",
                    src, GM0 / "aka.c", ROOT / "build/desync/libdsy4.a",
                    *subprocess.check_output(["pkg-config", "--cflags", "--libs", "sdl2"], text=True).split(),
                    "-lzstd", "-lz", "-lm", "-pthread", "-o", out / "probe"], check=True)


def compare(a, b, frames):
    result = subprocess.run([ROOT / "build/deepeel", "desync", a, b, "--domain", "rgb565"],
                            text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if result.returncode or f"identical over {frames} frame(s)" not in result.stdout.splitlines():
        raise ValueError(result.stdout)


def measure(out, project, frames, dest):
    dest.mkdir()
    fw = project.resolve() / ".pio/build/meta/firmware.elf"
    symbols = {name: int(addr, 16) for line in subprocess.check_output([NM, fw], text=True).splitlines()
               if len(parts := line.split()) == 3 for addr, _, name in [parts]}
    sizes = {name: int(size, 16) for line in subprocess.check_output([NM, "-S", fw], text=True).splitlines()
             if len(parts := line.split()) == 4 for _, size, _, name in [parts]}
    layout = [symbols["__end__"], symbols["p8_stack"], sizes["p8_stack"], symbols["p8_top"],
              symbols["heap"], sizes["heap"] // 4]
    layout.extend(symbols[k] for k in ("imm_lo", "buf_hi", "alloc_imm", "alloc_buf", "p8_gc", "p8_gc_count", "p8_heap_init"))
    (dest / "memory.in").write_text(" ".join(map(hex, layout)))
    addresses = [symbols[k] for k in ("_ZL11draw_screenv", "_ZL4feedv", "m0_lcd_send_rows")]
    for name, size in (("p8_screen", 8192), ("p8_frames", 4)):
        offset = symbols[name] - 0x20000000
        if not 0 <= offset <= 32768 - size:
            raise ValueError(name)
        addresses.append(offset)
    (dest / "addresses").write_text(" ".join(map(hex, addresses)) + f" {frames}\n")
    env = {k: v for k, v in os.environ.items() if not k.startswith(("EMU_", "DEEPEEL_DSY_"))}
    env.update(SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", EMU_NOPACE="1")
    with (dest / "gm0.log").open("w") as log:
        subprocess.run([out / "probe", fw.with_suffix(".bin"), "--target", "meta", "--frames",
                        str(500 + frames * 8)], cwd=dest, env=env, check=True, timeout=180,
                       stdout=log, stderr=subprocess.STDOUT)
    compare(dest / "source.dsy", dest / "panel.dsy", frames)
    rows = [list(map(int, line.split())) for line in (dest / "cycles").read_text().splitlines()]
    if len(rows) != frames or any(not 0 < c < span <= period or not 0 < wire <= pixels <= span
                                  for _, c, span, pixels, period, wire, clock in rows):
        raise ValueError(dest)
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("meta", type=Path)
    parser.add_argument("--frames", type=int, default=120)
    args = parser.parse_args()
    if args.frames < 1:
        parser.error("positive frame count required")
    out = Path(tempfile.mkdtemp(prefix="lcd.", dir=WORK))
    print(out, flush=True)
    build(out)
    memory = {}
    with (out / "summary.csv").open("w") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(["cart", "mode", "frames", "metric", "mean", "spread", "median", "peak", "frame"])
        for cart in ("0", "1"):
            runs = {"fast": [], "precise": []}
            reference = out / f"{cart}-fast-0/panel.dsy"
            for repeat in range(3):
                for mode in list(runs)[::(-1 if repeat % 2 else 1)]:
                    dest = out / f"{cart}-{mode}-{repeat}"
                    rows = measure(out, args.meta / cart / mode, args.frames, dest)
                    if dest / "panel.dsy" != reference:
                        compare(reference, dest / "panel.dsy", args.frames)
                    sample = list(map(int, (dest / "memory.out").read_text().split()))
                    if len(sample) != 22 or memory.setdefault((cart, mode), sample) != sample:
                        raise ValueError(f"inconsistent memory counters in {dest}")
                    runs[mode].append(rows)
                    print(dest.name, rows[0], flush=True)
            for mode, samples in runs.items():
                for i, key in enumerate(("conversion", "display", "pixels", "period", "wire", "ticks_per_ms"), 1):
                    averages = [mean(r[i] for r in run) for run in samples]
                    values = [median(r[i] for r in group) for group in zip(*samples)]
                    writer.writerow([cart, mode, args.frames, key, round(median(averages), 2),
                                     round(max(averages)-min(averages), 2), median(values),
                                     max(values), values.index(max(values))+1])

    with (out / "memory.csv").open("w") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(["cart", "mode", "frames", "c_bytes", "margin", "vals", "val_capacity",
                         "heap_peak", "heap_capacity", "collections", "post_gc_peak",
                         *(f"{kind}_{metric}" for kind in "str tab clo upv vals nodes chars".split()
                           for metric in ("count", "bytes"))])
        for (cart, mode), sample in memory.items():
            writer.writerow([cart, mode, args.frames, *sample])


if __name__ == "__main__":
    main()
