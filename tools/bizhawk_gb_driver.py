#!/usr/bin/env python3
"""deepeel desync source driver (protocol 1) for Game Boy movies, backed by a real BizHawk.

  deepeel desync run --platform gb --rom R --movie M --movie-id ID --domain wram \
      --source-driver tools/bizhawk_gb_driver.py --out DIR

The Game Boy core is picked from the movie header: `Core GBHawk` -> GBHawk, `Core Gambatte` recorded
with the DMG BootROM (GB_Firmware_World in the header) -> Gambatte+BootROM, otherwise plain Gambatte.
The emulator is the BizHawk build in ~/dev/BizHawk (override BIZHAWK_DIR), whatever revision recorded
the movie: the manifest names the TASVideos revision, the driver answers for it (DEEPEEL_SOURCE_EMU
is not needed) and the revision gap is reported in the log.  Captured at movie-frame-end; the label
shift between the BizHawk capture index and deepeel's frame number is the measured one (SHIFT).
"""
import json, os, struct, subprocess, sys, zipfile

HOME = os.path.expanduser("~")
BIZ = os.environ.get("BIZHAWK_DIR", HOME + "/dev/BizHawk")
EXE = os.environ.get("BIZHAWK_DSY", os.path.join(os.path.dirname(os.path.abspath(__file__)), "bizhawk_dsy/bin/Debug/net48/bizhawk_dsy.exe"))
# deepeel frame f == oracle capture index f + SHIFT[core]; the BootROM cores also carry the frames deepeel drops
SHIFT = {"pce": int(os.environ.get("BIZHAWK_PCE_SHIFT", "0")), "pcehawk": 0, "gb": -1, "gbbios": 334, "gbhawk": 333}
WRAM = 0x2000   # deepeel's Game Boy wram domain; the oracle may expose the 32 KiB CGB bank set


def identify():
    emu = os.environ.get("DEEPEEL_SOURCE_EMU", "")
    print(json.dumps({"protocol": 1, "emulator": emu, "platforms": ["gb", "pce"], "binary": os.path.realpath(EXE),
                      "capabilities": ["frame"]}))


def pick_core(movie, platform="gb"):
    if platform == "pce":   # BizHawk up to 2.4 recorded on PCEHawk, later on TurboNyma
        return os.environ.get("BIZHAWK_PCE_CORE", "pcehawk")
    with zipfile.ZipFile(movie) as z:
        head = z.read("Header.txt").decode("utf-8", "replace")
    core = next((l.split(" ", 1)[1].strip() for l in head.splitlines() if l.startswith("Core ")), "Gambatte")
    if core in ("GBHawk", "SubGBHawk"):
        return "gbhawk"
    return "gbbios" if "GB_Firmware_World" in head else "gb"


def read_dsy(path):
    d = open(path, "rb").read()
    assert d[:3] == b"DSY", "unexpected oracle stream"
    o, out = 4, {}
    while o < len(d):
        fr, n = struct.unpack_from("<IH", d, o); o += 6
        blocks = []
        for _ in range(n):
            l = d[o]; nm = d[o + 1:o + 1 + l].decode(); o += 1 + l
            sz = struct.unpack_from("<I", d, o)[0]; o += 4
            blocks.append((nm, d[o:o + sz])); o += sz
        out[fr] = blocks
    return out


def main():
    a = sys.argv[1:]
    if a == ["--identify"]:
        return identify()
    man = json.load(open(a[a.index("--manifest") + 1]))
    stream = a[a.index("--stream") + 1]
    outdir = os.path.dirname(os.path.abspath(a[a.index("--manifest") + 1]))
    tr = man["tracks"][0]
    rom = man["inputs"]["rom"]["path"]; movie = tr["movie"]["path"]
    first, last = man["first_frame"], man["last_frame"]
    wanted = set(tr.get("domains") or ["wram"])
    core = pick_core(movie, man["platform"])
    sh = SHIFT["pce" if man["platform"] == "pce" else core]
    deepeel = os.environ.get("DEEPEEL", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "deepeel"))
    masks = os.path.join(os.getcwd(), "oracle.masks")
    subprocess.run([deepeel, "desync", "masks", movie, masks], check=True, stdout=subprocess.DEVNULL)
    raw = os.path.join(os.getcwd(), "oracle.dsy")
    env = dict(os.environ, LD_LIBRARY_PATH=BIZ + "/output/dll")
    frames = last + sh + 2
    print("oracle core %s (movie says %s), shift %+d, %d frames" % (core, man["metadata"]["emulator"], sh, frames), file=sys.stderr)
    subprocess.run(["mono", EXE, core, rom, masks, raw, str(frames)], check=True, env=env, stdout=sys.stderr)
    cap = read_dsy(raw)
    drp = os.path.join(outdir, stream) + ".drp"   # DRP1 stream (refpipe.h): `deepeel desync ingest` turns it into the DSY4 stream
    with open(drp, "wb") as f:
        f.write(b"DRP1")
        for fr in range(first, last + 1):
            src = cap.get(fr + sh) or (cap.get(min(cap)) if fr + sh < min(cap) else None)   # before the first capture: power-on frame
            if src is None:
                sys.exit("oracle has no capture for frame %d" % fr)
            keep = [(n, b[:WRAM] if n == "wram" and man["platform"] == "gb" else b) for n, b in src if n in wanted]
            if {n for n, _ in keep} != wanted:
                sys.exit("oracle lacks a requested domain (%s)" % ",".join(sorted(wanted)))
            f.write(struct.pack("<IIH", fr, 2 + sum(1 + len(n.encode()) + 4 + len(b) for n, b in keep), len(keep)))
            for n, b in keep:
                f.write(bytes([len(n)]) + n.encode() + struct.pack("<I", len(b)) + b)

    subprocess.run([deepeel, "desync", "ingest", drp, os.path.join(outdir, stream), "--aligned"], check=True, stdout=sys.stderr)
    os.unlink(drp)

if __name__ == "__main__":
    main()
