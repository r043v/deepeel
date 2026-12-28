"""Integration test for P02. Requires the P01 generator and the DSY4 build."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from pico8_baseline import CART, GEN
from pico8_capture import build


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--generator", type=Path, default=GEN)
    parser.add_argument("--deepeel", type=Path, default=ROOT / "build/deepeel")
    parser.add_argument("--lib", type=Path, default=ROOT / "build/desync/libdsy4.a")
    parser.add_argument("--femto", type=Path, default=ROOT.parent / "femto8")
    args = parser.parse_args()
    env = {k: v for k, v in os.environ.items() if not k.startswith("DEEPEEL_DSY_")}
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        cart = folder / "mixed.p8"
        # Cyclic references, a shared object and an equal but distinct table.
        cart.write_text(CART.replace(" step=counter(0)", """ step=counter(0)
 root={a={},b={}}
 root.self=root
 root.alias=root.a""").replace(" t.x=step", """ if btn(5) then root.alias=root.b end
 if btn(0) then pal(1,2,1) end
 if btn(1) then rnd(1) end
 if btn(2) then sfx(0) end
 t.x=step""") + "__sfx__\n00080000" + "18070" * 32 + "\n")
        project = folder / "game"
        subprocess.run([args.generator, cart, "--target", "desktop", "-o", project], check=True)
        reference = build(folder, project, args.femto, args.lib)
        script = "30:16:10"

        def capture(exe, name, inputs=script, restore=0):
            path = folder / (name + ".dsy")
            subprocess.run([exe, cart, path, "600", inputs, str(restore)], check=True, env=env)
            return path

        oracle = capture(reference, "femto")
        native = build(folder, project, None, args.lib)
        base = capture(native, "base")

        def compare(other, domain=None, frame=None, offset=None):
            cmd = [args.deepeel, "desync", base, other, "--window", "1"]
            if domain:
                cmd.extend(["--domain", domain])
            result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    env=env, text=True)
            expected = ["identical over 600 frame(s)"] if frame is None else [
                f"A frame {frame}, B frame {frame}", f"block {domain}", f"first at +{offset}"]
            if result.returncode != int(frame is not None) or any(
                    part not in result.stdout for part in expected):
                raise AssertionError(result.stdout)
            if domain and "only in" in result.stdout:
                raise AssertionError(result.stdout)

        for domain in ("input", "screen", "palette", "rng", "fps"):
            compare(oracle, domain)
        compare(capture(native, "repeat"))
        compare(capture(native, "restored", restore=301))
        changed = capture(native, "changed", script + ",100:16:1", 99)
        compare(changed, "input", 101, "0000")
        compare(changed, "screen", 102, "0299")
        alias = capture(native, "alias", script + ",100:32:1")
        compare(alias, "screen")
        compare(alias, "logic", 102, "")
        effects = capture(native, "effects", script + ",100:7:1")
        compare(effects, "palette", 102, "0011")
        compare(effects, "rng", 102, "")
        compare(effects, "audio", 102, "")
        compare(effects, "screen")
        print("PICO-8 DSY4: femto8, replay, restore, input, screen, aliases, palette, RNG and audio OK")


if __name__ == "__main__":
    main()
