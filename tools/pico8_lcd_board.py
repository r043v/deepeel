"""Build a META LCD timing probe in a private copy. Never upload automatically."""
from pathlib import Path
import shutil
import subprocess
import struct
import sys
import tempfile

from pico8_baseline import ROOT, WORK


def build(project):
    out = Path(tempfile.mkdtemp(prefix="lcd-board.", dir=WORK))
    print(out, flush=True)
    shutil.copytree(project, out, dirs_exist_ok=True, ignore=shutil.ignore_patterns(".pio", "firmware.map"))
    shutil.copy(ROOT / "tools/pico8/lcd_board.h", out / "src")
    main = out / "src/p8_main.cpp"
    code = main.read_text()
    for anchor, replacement in (
        ("static void feed(void) {", '#include "lcd_board.h"\n{}'),
        ("    const unsigned y = feed_row;", "{}\n    uint32_t before = probe_timer();"),
        ("    feed_row = (uint8_t)(y + 1);", """    asm volatile ("" ::: "memory");
    uint32_t after = probe_timer();
    if (probe_active) {{
        probe_cycles += before - after + (after > before ? p8_lcd_probe.ticks_ms : 0);
        probe_rows++;
    }}
{}"""),
        ("    if (feed_row < P8_H) feed();", "{} else probe_end();"),
        ("        p8_screen_busy = 1;", "        probe_begin();\n{}"),
    ):
        if code.count(anchor) != 1:
            raise ValueError(anchor)
        code = code.replace(anchor, replacement.format(anchor))
    main.write_text(code)
    subprocess.run(["pio", "run", "-j", "3"], cwd=out, check=True)


def report(path):
    data = bytes.fromhex(" ".join(line.split(maxsplit=1)[1] for line in path.read_text().splitlines()))
    ticks, cpu, spi, done = struct.unpack_from("<4I", data)
    if len(data) != 112 or done != 360 or not ticks:
        raise ValueError("incomplete probe")
    print("batch,ticks_per_ms,cpu_setting,spi_setting,frames,rows,cycles,peak_cycles,cycle_frame,"
          "us,peak_us,us_frame,conversion_ms,display_ms")
    for i in range(3):
        rows, cycles, peak, frame, us, peak_us, us_frame, frames = struct.unpack_from("<8I", data, 16 + i * 32)
        if frames != 120 or rows != 128 * frames:
            raise ValueError("missing DMA rows")
        print(i + 1, ticks, cpu, spi, frames, rows, cycles, peak, frame, us, peak_us, us_frame,
              round(cycles / frames / ticks, 6), round(us / frames / 1000, 6), sep=",")


if __name__ == "__main__":
    if sys.argv[1] == "--report":
        report(Path(sys.argv[2]))
    else:
        build(Path(sys.argv[1]))
