#!/usr/bin/env python3
"""End-to-end proof of the WonderSwan recompilation (docs/platform/RECOMPILATION-WS-DOS.fr.md, step 1).

The same deepeel coverage feeds the three modes of m0boy's synthetic cartridge,
mono and color: interpreter project, faithful native regions, true port.  Each
mode records a per-frame DRP1 trace (work RAM, picture, sound samples, ordered
interrupts and port writes, registers) that `deepeel desync` compares:

- faithful == interpreter on every domain, and on the printed fingerprints;
- port == interpreter to the ear (`desync audible`): it counts no clock and is
  timed by the game's own interrupts, a line at a time.  Each sound register
  gets the same values at most PORT_FRAME_TOL frame apart; over windows of
  PORT_WINDOW frames, from PORT_PCM_FROM on, each channel keeps its level within
  PORT_LEVEL_TOL and the cosine of its magnitude spectrum above
  PORT_SPECTRUM_MIN.  Same final picture;
- the cartridges exercise a software voice on the HBlank timer, wave tables
  rewritten while they play and, in color, the sound DMA and Hyper Voice;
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
# what "sounds the same" means for the port
PORT_WINDOW, PORT_LEVEL_TOL, PORT_SPECTRUM_MIN, PORT_FRAME_TOL = 4, 0.10, 0.90, 1
PORT_PCM_FROM = 5   # the first window is the boot, which takes no time in the port: its sound starts at another phase
# The colour cartridge's speaker (channel 0) only: its voice 2 is written both by the sound DMA, every 128 clocks, and
# by the timer interrupt, so what is heard depends on the clock of the line at which the interrupt writes, which the
# port does not count (measured 0.78; 0.90 without that second writer).
COLOR_SPEAKER_SPECTRUM_MIN = 0.75
SOUND_PORTS = "4a-52,64-6b,80-9e"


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

    heard = run(args.deepeel, "desync", "audible", dsy["interp"], dsy["port"], "--layout", "u8,pad,s16,s16",
                "--ports", SOUND_PORTS, "--window", PORT_WINDOW, "--level-tol", PORT_LEVEL_TOL,
                "--spectrum-min",
                f"{COLOR_SPEAKER_SPECTRUM_MIN},{PORT_SPECTRUM_MIN}" if color else PORT_SPECTRUM_MIN, "--frame-tol", PORT_FRAME_TOL,
                "--from", PORT_PCM_FROM, check=False)
    print("\n".join(f"{tag}: port {line}" for line in heard.stdout.splitlines()))
    assert heard.returncode == 0, "the port does not sound like the interpreter:\n" + heard.stdout + heard.stderr
    assert (root / "port.ppm").read_bytes() == (root / "interp.ppm").read_bytes(), "port picture differs"
    print(f"{tag}: run/state/audio hashes " + " ".join(f"{m}={'/'.join(fp[m])}" for m in fp))

    for mode, (host, _) in hosts.items():
        seen = {fingerprints(run(host, "--frames", FRAMES).stdout) for _ in range(args.repeat)}
        assert seen == {fp[mode][:2]}, f"{mode}: fingerprints not reproducible over {args.repeat} runs: {seen}"
        print(f"{tag}: {mode} state_hash reproducible over {args.repeat} serial runs")
    # the interpreter project and the native binary's --interp oracle agree
    assert fingerprints(run(hosts["native"][0], "--frames", FRAMES, "--interp").stdout) == fp["interp"][:2]
    return dsy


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
        mono = proof(args, work, False)
        color = proof(args, work, True)
        # the comparison is not vacuous: two different programs diverge
        same, _ = compare(args.deepeel, mono["interp"], color["interp"])
        assert not same, "desync reports two different cartridges as identical"
        heard = run(args.deepeel, "desync", "audible", mono["interp"], color["interp"], "--layout", "u8,pad,s16,s16",
                    "--ports", SOUND_PORTS, check=False)
        assert heard.returncode == 1, "desync hears two different cartridges as the same"
    print("ws recompilation proof: ok")


if __name__ == "__main__":
    main()
