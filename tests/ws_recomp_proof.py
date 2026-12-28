#!/usr/bin/env python3
"""End-to-end proof of the WonderSwan recompilation (docs/platform/RECOMPILATION-WS-DOS.fr.md, step 1).

The same deepeel coverage feeds the three modes of m0boy's synthetic cartridge,
mono and color: interpreter project, faithful native regions, true port.  Each
mode records a per-frame DRP1 trace (work RAM, picture, sound samples, ordered
interrupts and port writes, registers) that `deepeel desync` compares:

- faithful == interpreter on every domain, and on the printed fingerprints;
- port == interpreter on picture and events, frame by frame (the frame end is
  the shared synchronisation point).  Sound is compared too: the port counts no
  cycles, so a sound register write takes effect at the synchronisation point
  and the sample stream differs.  That criterion is OPEN: the test then exits
  77 (skipped), never 0;
- a success obtained by falling back to the interpreter is refused;
- the fingerprints of each mode are identical over --repeat serial runs.

Usage: ws_recomp_proof.py DEEPEEL M0RECOMP [--work DIR] [--repeat N]
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

M0BOY = Path(os.environ.get("M0BOY_DIR") or Path(__file__).resolve().parents[2] / "m0boy")
sys.path.insert(0, str(M0BOY / "tests"))
from ws_fixture import fixture  # noqa: E402

ENV = dict(os.environ, SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="dummy")
FRAMES = 60
# a native run may interpret at most this share of the interpreter's instructions
FALLBACK_SHARE = 0.10


def run(*args, check=True):
    p = subprocess.run([str(a) for a in args], env=ENV, text=True, capture_output=True, timeout=600)
    if check and p.returncode:
        raise RuntimeError(" ".join(map(str, args)) + "\n" + p.stdout + p.stderr)
    return p


def build(m0recomp, rom, out, *extra):
    report = run(m0recomp, "--system", "ws", rom, "--target", "desktop",
                 "--output-prefix", "proof", "-o", out, *extra).stdout
    run("cmake", "-G", "Ninja", "-S", out / "host", "-B", out / "build")
    run("cmake", "--build", out / "build", "-j1")
    return out / "build" / "proof_host", report


def fingerprints(text):
    m = re.search(r"run_hash=([0-9a-f]+) state_hash=([0-9a-f]+) steps=\d+", text)
    a = re.search(r"audio_hash=([0-9a-f]+)", text)
    assert m, text
    return (m.group(1), m.group(2)) + ((a.group(1),) if a else ())


def stats(text):
    m = re.search(r"stats regions_entered=(\d+) entries=(\d+) waits=(\d+) interpreted:(.*)", text)
    assert m, text
    reasons = {k: int(v) for k, v in re.findall(r"(\w+)=(\d+)", m.group(4))}
    return {"regions": int(m.group(1)), "entries": int(m.group(2)), "waits": int(m.group(3)), "interpreted": reasons}


def compare(deepeel, a, b, *domains):
    """deepeel desync on two captures; (identical, report)."""
    args = [deepeel, "desync", a, b]
    for name in domains:
        args += ["--domain", name]
    p = run(*args, check=False)
    if p.returncode not in (0, 1):
        raise RuntimeError(f"desync failed ({p.returncode}):\n{p.stdout}{p.stderr}")
    return p.returncode == 0, p.stdout + p.stderr


def proof(args, work, color):
    tag = "color" if color else "mono"
    root = work / tag
    shutil.rmtree(root, ignore_errors=True)
    root.mkdir(parents=True)
    rom = root / ("proof.wsc" if color else "proof.ws")
    rom.write_bytes(fixture(color=color, av=True)[0])

    cov = root / "deepeel.cov"
    run(args.deepeel, "ws", "explore", rom, "--attract-frames", "0", "--max-total", "200000", "--cov", cov)
    heads = [r for r in cov.read_text().splitlines()
             if r and not r.startswith("#") and int(r.split()[2], 16) & 0x21 == 0x21]
    assert heads, "deepeel gave no executed head"

    hosts = {}
    for mode, extra in (("interp", ["--interp"]), ("native", ["--coverage", cov]),
                        ("port", ["--coverage", cov, "--ws-port"])):
        hosts[mode] = build(args.m0recomp, rom, root / mode, *extra)

    out, fp, st, dsy = {}, {}, {}, {}
    for mode, (host, _) in hosts.items():
        drp = root / f"{mode}.drp"
        dsy[mode] = root / f"{mode}.dsy"
        out[mode] = run(host, "--frames", FRAMES, "--ppm", root / f"{mode}.ppm",
                        "--ram-dump", root / f"{mode}.ram", "--trace", drp, "--stats").stdout
        fp[mode], st[mode] = fingerprints(out[mode]), stats(out[mode])
        run(args.deepeel, "desync", "ingest", drp, dsy[mode], "--aligned")
        drp.unlink(missing_ok=True)
        shutil.copy(f"{drp}.fields", f"{dsy[mode]}.map")   # field names of the "state" domain

    total = st["interp"]["interpreted"]["off"] + sum(
        v for k, v in st["interp"]["interpreted"].items() if k != "off")
    report = re.search(r"instructions:\s+(\d+) translated", hosts["native"][1])
    print(f"{tag}: heads={len(heads)} translated={report.group(1) if report else '?'} "
          f"interpreter_instructions={total}")
    for mode in ("native", "port"):
        s = st[mode]
        fallback = sum(s["interpreted"].values())
        print(f"{tag}: {mode} regions_entered={s['regions']} entries={s['entries']} waits={s['waits']} "
              f"interpreted={fallback} {s['interpreted']}")
        assert s["regions"] > 0 and s["entries"] > 0, f"{mode}: no translated region ran"
        assert s["waits"] > 0, f"{mode}: no wait was skipped"
        assert fallback <= FALLBACK_SHARE * total, \
            f"{mode}: {fallback} of {total} instructions interpreted: success by fallback refused"

    # the captures carry something to compare: sound that changes and events
    mono_silent = (root / "interp.ppm").read_bytes()
    assert len(set(mono_silent.partition(b"\n255\n")[2])) > 1, "blank screen"
    assert fp["interp"][2] != "811c9dc5", "no sound sample"

    # desync first: it names the frame, the domain and the field
    same, text = compare(args.deepeel, dsy["interp"], dsy["native"])
    if not same:   # name the instruction: every point of the native run must be on the interpreter's path
        for mode in ("interp", "native"):
            run(hosts[mode][0], "--frames", FRAMES, "--sync-log", root / f"{mode}.sync")
        text += run(args.deepeel, "desync", "syncpoints", root / "interp.sync", root / "native.sync", check=False).stdout
    assert same, "faithful native diverges from the interpreter:\n" + text
    assert fp["native"] == fp["interp"], f"fingerprints differ: {fp}"
    assert (root / "native.ram").read_bytes() == (root / "interp.ram").read_bytes(), "RAM differs"
    assert (root / "native.ppm").read_bytes() == (root / "interp.ppm").read_bytes(), "picture differs"

    same, text = compare(args.deepeel, dsy["interp"], dsy["port"], "screen", "events")
    assert same, "port diverges from the interpreter (picture, events):\n" + text
    port_audio, text = compare(args.deepeel, dsy["interp"], dsy["port"], "audio")
    print(f"{tag}: port audio " + ("identical" if port_audio else "DIFFERS (open criterion):\n" + text[:600]))
    for domain in ("wram", "regs", "state"):
        same, text = compare(args.deepeel, dsy["interp"], dsy["port"], domain)
        print(f"{tag}: port {domain} {'identical' if same else 'differs'}")
        if not same:
            print(text[:900])
    print(f"{tag}: run/state/audio hashes " + " ".join(f"{m}={'/'.join(fp[m])}" for m in fp))

    for mode, (host, _) in hosts.items():
        seen = {fingerprints(run(host, "--frames", FRAMES).stdout) for _ in range(args.repeat)}
        assert seen == {fp[mode][:2]}, f"{mode}: fingerprints not reproducible over {args.repeat} runs: {seen}"
        print(f"{tag}: {mode} state_hash reproducible over {args.repeat} serial runs")
    # the interpreter project and the native binary's --interp oracle agree
    assert fingerprints(run(hosts["native"][0], "--frames", FRAMES, "--interp").stdout) == fp["interp"][:2]
    return dsy, port_audio


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("deepeel", type=Path)
    ap.add_argument("m0recomp", type=Path)
    ap.add_argument("--work", type=Path)
    ap.add_argument("--repeat", type=int, default=100)
    args = ap.parse_args()
    args.deepeel, args.m0recomp = args.deepeel.resolve(), args.m0recomp.resolve()
    with tempfile.TemporaryDirectory(prefix="ws_proof_") as tmp:
        work = args.work.resolve() if args.work else Path(tmp)
        mono, mono_audio = proof(args, work, False)
        color, color_audio = proof(args, work, True)
        # the comparison is not vacuous: two different programs diverge
        same, _ = compare(args.deepeel, mono["interp"], color["interp"])
        assert not same, "desync reports two different cartridges as identical"
    if not (mono_audio and color_audio):
        print("ws recompilation proof: faithful native and port picture/events ok; port sound OPEN")
        sys.exit(77)
    print("ws recompilation proof: ok")


if __name__ == "__main__":
    main()
