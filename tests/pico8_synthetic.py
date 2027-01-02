"""The synthetic scenarios, and their repeated recording for pico8_cost.py."""
import json
import os
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import tempfile

from pico8_desync import ROOT, SCRIPT, cartridges
from pico8_random import FRAMES, Program
from pico8_baseline import CART, WORK, digest, GEN
from pico8_corpus import run_cart


def scenarios():
    for name, source in cartridges():
        cases = [("base", 600, SCRIPT)]
        if name == "mixed":
            for case, mask in (("changed", 16), ("alias", 32), ("effects", 7)):
                cases.append((case, 600, f"{SCRIPT},100:{mask}:1"))
        yield name, source, cases
    for seed in range(1, 6):
        source = CART.split("function counter")[0] + Program(seed).cart() + "__gfx__\n"
        yield f"seed{seed}", source, [("base", FRAMES, "")]


def main():
    for key in list(os.environ):
        if key.startswith(("P8_", "DEEPEEL_DSY_")):
            del os.environ[key]
    out = Path(tempfile.mkdtemp(prefix="synthetic.", dir=WORK))
    print(out, flush=True)
    lib = ROOT / "build/desync/libdsy4.a"
    tools = (GEN, ROOT / "build/deepeel", lib)
    (out / "tools.json").write_text(json.dumps({p.name: digest(p) for p in tools}))

    def run(item):
        name, source, cases = item
        cart = out / (name + ".p8")
        cart.write_text(source)
        rows = []
        run_cart(out, name, cart, cases, lambda **row: rows.append(row))
        (out / name / "results.json").write_text(json.dumps(rows, indent=2))
        return rows

    failed = False
    with ThreadPoolExecutor(max_workers=8) as pool:
        for rows in pool.map(run, scenarios()):
            for row in rows:
                if "error" in row:
                    print(row)
                    failed = True
    if failed:
        raise SystemExit(1)
    print("synthetic corpus recorded")


if __name__ == "__main__":
    main()
