"""Verify repeated DSY4 recordings against the F0 synthetic corpus."""
import json
import os
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import tempfile

from pico8_desync import ROOT, SCRIPT, cartridges
from pico8_random import FRAMES, Program
from pico8_baseline import CART, M0, WORK, digest, GEN
from pico8_capture import build
from pico8_corpus import run_cart

GOLDEN = Path(__file__).with_name("pico8_f0.json")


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
    tools = (GEN, GEN.with_name("p8c"), ROOT / "build/deepeel", lib)
    (out / "tools.json").write_text(json.dumps({p.name: digest(p) for p in tools}))
    reference = build(out, M0 / "targets/common", ROOT.parent / "femto8", lib)

    def run(item):
        name, source, cases = item
        cart = out / (name + ".p8")
        cart.write_text(source)
        rows = []
        run_cart(out, name, cart, cases, lambda **row: rows.append(row), reference)
        (out / name / "results.json").write_text(json.dumps(rows, indent=2))
        return rows

    results = {}
    failed = False
    with ThreadPoolExecutor(max_workers=8) as pool:
        for rows in pool.map(run, scenarios()):
            for row in rows:
                if "error" in row:
                    print(row)
                    failed = True
                elif "sha256" in row:
                    key = "/".join(row[k] for k in ("index", "case", "mode") if k in row)
                    results[key] = row["sha256"]
    if failed:
        raise SystemExit(1)
    (out / GOLDEN.name).write_text(json.dumps(results, sort_keys=True, indent=2) + "\n")
    expected = json.loads(GOLDEN.read_text()) if GOLDEN.exists() else {}
    changed = sorted(k for k in results.keys() | expected.keys() if results.get(k) != expected.get(k))
    if changed:
        raise SystemExit(f"{len(changed)} missing or changed fingerprints: {changed}")
    print(f"{len(results)} fingerprints verified")


if __name__ == "__main__":
    main()
