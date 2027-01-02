"""Build and run a DSY4 producer from a generated desktop project."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools/pico8"

def build(folder, project, lib, *, gc_stress=False, opaque_frames=False,
          frame_wrapper=None, instructions=False, phases=False):
    exe = folder / "capture"
    src = project / "src"
    if "P8_CAPTURE_IDENTITIES" not in (src / "p8_gen.c").read_text():
        raise ValueError("regenerate this project: it has no capture identities")
    cmd = ["cc", "-O2", "-std=gnu11", "-I", ROOT / "desync/include",
           "-I", project / "host", TOOLS / "capture.c", "-I", TOOLS]
    if frame_wrapper:
        cmd.extend(["-Wl,--wrap=dp_dsy_frame", frame_wrapper])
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
    unit.write_text('#include "p8rt.h"\n#include "identities.h"\n'
                    '#define P8_CAPTURE_IDENTITIES\n#include "p8_gen.c"\n')
    cmd.extend(["-DP8_HEAP_BYTES=65536", "-DP8_STACK_VALS=4096", "-I", src, unit])
    cmd.extend([src / "p8gfx.c", src / "p8lib.c", main, src / "p8_audio.c", src / "p8_cart.c"])
    subprocess.run([*cmd, lib, "-lzstd", "-pthread", "-lm", "-o", exe], check=True)
    return exe


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("project", type=Path)
    parser.add_argument("out", type=Path)
    parser.add_argument("--cart", type=Path)
    parser.add_argument("--frames", type=int, default=600)
    parser.add_argument("--restore-at", type=int, default=0)
    parser.add_argument("--gc-interval", type=int, default=None,
                        help="periodic collection interval (default 10, 0 disables periodic GC)")
    parser.add_argument("--input", default="")
    parser.add_argument("--lib", type=Path, default=ROOT / "build/desync/libdsy4.a")
    args = parser.parse_args()
    if args.gc_interval is not None and not 0 <= args.gc_interval < 2**32:
        parser.error("--gc-interval requires an unsigned 32-bit interval")
    if not 0 <= args.restore_at < args.frames < 2**32:
        parser.error("require 0 <= restore-at < frames < 2^32")
    if args.input and not re.fullmatch(r"\d+:\d+:\d+(,\d+:\d+:\d+)*", args.input):
        parser.error("input must be frame:buttons:length triples")
    with tempfile.TemporaryDirectory() as tmp:
        exe = build(Path(tmp), args.project, args.lib)
        subprocess.run([exe, args.cart or "-", args.out, str(args.frames), args.input,
                        str(args.restore_at), *([] if args.gc_interval is None else [str(args.gc_interval)])],
                       check=True)


if __name__ == "__main__":
    main()
