"""Permute the physical representation of a single generated cartridge."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from pico8_baseline import GEN
from pico8_capture import build
from pico8_compare import command


def reverse_rows(text, pattern):
    rows = re.findall(pattern, text, re.M)
    assert len(rows) >= 2
    return re.sub(pattern, lambda _: rows.pop(), text, flags=re.M)


def main():
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        cart = folder / "bindings.p8"
        cart.write_text("""pico-8 cartridge // http://www.pico-8.com
version 8
__lua__
local a,b=1,2
function left() return a+b end
function right() return b-a end
x=left
y=right
z=sin
function _draw() cls(1) end
__gfx__
""")
        project = folder / "game"
        subprocess.run([GEN, cart, "--target", "desktop", "-o", project], check=True)
        gen = project / "src/p8_gen.c"
        natives = project / "src/p8_natives.def"
        original = gen.read_text()
        obj = folder / "game.o"
        subprocess.run(["cc", "-O2", "-c", gen, "-o", obj], check=True)
        assert not re.search("p8_bindings|p8_identities", subprocess.check_output(["nm", obj], text=True))

        def trace(name, source):
            gen.write_text(source)
            exe = build(folder, project, None, ROOT / "build/desync/libdsy4.a")
            path = folder / (name + ".dsy")
            subprocess.run([exe, cart, path, "12", "", "0"], check=True)
            return path

        base = trace("base", original)
        changed = reverse_rows(original, r'^    \{ "\w+", &G\d+ \},$')
        changed = reverse_rows(changed, r'^    visit\(&G\d+\);$')
        changed = reverse_rows(changed, r'^    \{ f\d+, .*')
        changed = re.sub(r'\bf([12])\b', lambda m: "f" + str(3-int(m[1])), changed)
        changed, count = re.subn(r'up\[([01])\]', lambda m: f"up[{1-int(m[1])}]", changed)
        assert count == 8
        changed, count = re.subn(r'("[ab]"), ("[ab]")', r'\2, \1', changed)
        assert count == 2
        natives.write_text(reverse_rows(natives.read_text(), r'^P8_NATIVE\(.*'))
        same = trace("permuted", changed)
        exe = ROOT / "build/deepeel"
        subprocess.run(command(exe, base, same), check=True)
        # Exchange only the writes to x and y. The displayed pixels stay unchanged.
        slots = dict(re.findall(r'\{ "([xy])", &(G\d+) \}', changed))
        swap = {slots["x"]: slots["y"], slots["y"]: slots["x"]}
        broken, count = re.subn(r'G\d+(?= = (?:\*&)?R\[)', lambda m: swap.get(m[0], m[0]), changed)
        assert count >= 2 and broken != changed
        # Independently detect bad lexical identities and capture names even
        # when graph topology, scalar values and all external outputs agree.
        wrong_id, count = re.subn(r'(\{ f[12], )([12]),',
                                  lambda m: f"{m[1]}{3-int(m[2])},", changed)
        assert count == 2
        wrong_name = changed.replace('"a", "b", 0', '"a", "c", 0')
        assert wrong_name != changed
        for label, unit in (("writes", broken), ("ordinal", wrong_id), ("name", wrong_name)):
            bad = trace(label, unit)
            subprocess.run(command(exe, base, bad, shared=True), check=True)
            run = subprocess.run(command(exe, base, bad), text=True, capture_output=True)
            assert run.returncode == 1 and "block logic" in run.stdout and "A frame 1, B frame 1" in run.stdout, run
            print(f"PICO-8: {label} mismatch detected in logic at frame 1")


if __name__ == "__main__":
    main()
