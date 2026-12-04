#!/usr/bin/env python3
"""Replay local TASVideos films one by one against their source emulator and record S / divergence per emulator revision.

  tools/compat_matrix.py list [PLATFORM]          inventory (emulator revision -> films with a local ROM)
  tools/compat_matrix.py run PLATFORM [--frames N] [--max-tries 3] [--want 2]
Results are appended to output/compat/results.jsonl; an emulator revision stops after --want confirmed syncs
(two syncs on one emulator mean that emulator is in sync) or --max-tries attempts.  Observations of the tool only.
"""
import glob, hashlib, json, os, re, subprocess, sys, zipfile, collections

HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(HERE)
T = ROOT + "/build/tasdb"; R = os.path.expanduser("~/dev/m0boy/roms"); OUT = ROOT + "/output/compat"
DRIVER = HERE + "/bizhawk_gb_driver.py"
ROMS = {  # TASVideos game id -> (platform for desync run, [candidate ROMs])
    "1": ("nes", ["nes/Super Mario Bros. (World).nes"]), "26": ("nes", ["nes/DuckTales (Europe).nes"]),
    "197": ("gb", ["gb/Super Mario Land (World).gb", "gb/Super Mario Land (World) (Rev A).gb"]),
    "226": ("gb", ["gb/Legend of Zelda, The - Link's Awakening (USA, Europe).gb"]),
    "452": ("gb", ["gb/Super Mario Land 2 - 6 Golden Coins (USA, Europe).gb"]),
    "311": ("gb", ["cgb/Legend of Zelda, The - Link's Awakening DX (U) (V1.0) [C][!].gb", "cgb/Zelda no Densetsu - Yume o Miru Shima DX (J) (V1.0) [C][!].gbc"]),
    "294": ("gb", ["cgb/Pokemon - Crystal Version (USA, Europe).gbc", "cgb/Pokemon - Crystal Version (USA, Europe) (Rev A).gbc"]),
    "3664": ("gb", ["cgb/Pokemon - Crystal Version (USA, Europe).gbc"]),
    "115": ("md", ["md/Bare Knuckle - Ikari no Tetsuken ~ Streets of Rage (World).md"]),
    "127": ("md", ["md/Sonic The Hedgehog 3 (USA).md"]), "248": ("md", ["md/Sonic The Hedgehog (USA, Europe).md"]),
    "2168": ("pce", ["pce/Bonk III - Bonk's Big Adventure (USA).pce"]),
    "211": ("snes", ["snes/Illusion of Gaia (USA).sfc"]), "249": ("snes", ["snes/Plok (USA).sfc"]),
    "604": ("sms", ["sms/Alex Kidd in Miracle World (UE) (V1.1) [!].sms", "sms/Alex Kidd in Miracle World (J) [!].sms"]),
    "553": ("sms", ["sms/Castle of Illusion Starring Mickey Mouse (U) (V1.1) [!].sms", "sms/Castle of Illusion Starring Mickey Mouse (U) (V1.0) [!].sms"]),
    "964": ("sms", ["sms/Sonic The Hedgehog (UE) [!].sms"]),
    "587": ("gg", ["gg/Sonic the Hedgehog (USA).gg"]),
}

def norm(e):  # one family per emulator revision, case and cosmetic suffixes folded
    e = re.sub(r"\s+", " ", e.strip()).replace("Bizhawk", "BizHawk").replace("Fceux", "FCEUX").replace("fceux", "FCEUX"); return e

def inventory():
    pubs, subs = {}, {}
    for f in glob.glob(T + "/pubs/*.tsv"):
        for l in open(f): x = l.rstrip("\n").split("\t"); pubs[x[0]] = (os.path.basename(f)[:-4], x[5], x[3], x[-1])
    for f in glob.glob(T + "/subs/*.tsv"):
        for l in open(f): x = l.rstrip("\n").split("\t"); subs[x[0]] = (os.path.basename(f)[:-4], x[7], x[3], x[-1])
    rows = []
    for g in sorted(os.listdir(T + "/movies"), key=int):
        for m in sorted(os.listdir(f"{T}/movies/{g}")):
            r = (pubs if m[-1] == "M" else subs).get(m[:-1])
            fs = [f for f in os.listdir(f"{T}/movies/{g}/{m}") if not f.endswith(".json")]
            if r and fs and r[0] != "FDS": rows.append({"game": g, "id": m, "sys": r[0], "emu": norm(r[1]), "raw": r[1], "file": f"{T}/movies/{g}/{m}/{fs[0]}", "title": r[3][:70]})
    return rows

SNES_FRAMES = {"lsnes": 300, "BizHawk": 120, "Snes9x": 1200}

def film_rom_mismatch(movie, rom_path):
    """True when a .bk2 header names a ROM SHA1 that matches neither the file nor the file without its 16-byte iNES header."""
    if not movie.endswith(".bk2"): return False
    try: hdr = zipfile.ZipFile(movie).read("Header.txt").decode("utf-8", "replace")
    except (OSError, KeyError, zipfile.BadZipFile): return False
    m = re.search(r"^SHA1\s+([0-9A-Fa-f]{40})", hdr, re.M)
    if not m: return False
    data = open(rom_path, "rb").read()
    return m.group(1).lower() not in (hashlib.sha1(data).hexdigest(), hashlib.sha1(data[16:]).hexdigest())

def film_starts_from_savestate(movie):
    """True for an .fm2 with an embedded savestate line or a .bk2 flagged StartsFromSavestate: the zero-RAM cold start cannot match it."""
    try:
        if movie.endswith(".bk2"): return "StartsFromSavestate" in zipfile.ZipFile(movie).read("Header.txt").decode("utf-8", "replace")
        if movie.endswith(".fm2"):
            for l in open(movie, errors="replace"):
                if l.startswith("savestate "): return True
                if l.startswith("|"): break
    except (OSError, KeyError, zipfile.BadZipFile): pass
    return False

def run_case(plat, rom, c, frames):
    # the tool reports only the first divergence: follow transient ones (healed_frame) to see whether the run ends in a match or a sustained divergence
    ff, blips, res = 0, [], None
    res = run_once(plat, rom, c, frames, 0)
    try: sc = json.load(open(f"{OUT}/{c['id']}/report.json"))[0].get("screen")
    except (OSError, ValueError, IndexError, KeyError): sc = None
    if sc:   # the screen decides (src/core/screencmp.h): a RAM byte that differs while the game screen stays equal is not a desync
        ram = res if res.startswith("diverged") else "RAM equal"
        txt = "%d frames, screen %.2f%% mean, %d/%d frames over %g%%, longest run %d; %s" % (sc["compared"], sc["mean_pct"], sc["off"], sc["compared"], sc["threshold_pct"], sc["longest_run"], ram[:90])
        if sc["verdict"] == "match" or (res.startswith("match") and sc["verdict"] != "diverged"): return "match (%s)" % txt   # equal RAM outweighs a short screen blip (panel cores are approximate pictures)
        return "diverged (frame %d, screen %s, %s)" % (sc["first_off"], "sustained" if sc["verdict"] == "diverged" else "transient", txt)
    for i in range(8):
        if i: res = run_once(plat, rom, c, frames, ff)
        try: rj = json.load(open(f"{OUT}/{c['id']}/report.json"))[0]
        except (OSError, ValueError, IndexError, KeyError): break
        if not res.startswith("diverged") or rj.get("persistence") != "transient" or not rj.get("healed_frame"): break
        (blips.append(str(rj["frame_a"])) if rj["frame_a"] > 2 else None); ff = rj["healed_frame"]
    if blips and res.startswith("match"): return "diverged (transient at frames %s, then match)" % ",".join(blips)
    if blips: return "diverged (transient at frames %s, then %s" % (",".join(blips), res.split("(", 1)[-1])
    return res

def run_once(plat, rom, c, frames, ff=0):
    if plat == "snes": frames = next(v for k, v in SNES_FRAMES.items() if k in c["emu"])
    d = f"{OUT}/{c['id']}"; subprocess.run(["rm", "-rf", d])
    cmd = [ROOT + "/build/deepeel", "desync", "run", "--platform", plat, "--rom", R + "/" + rom, "--movie", c["file"], "--movie-id", c["id"],
           "--domain", "wram", "--frames", str(frames), "--core", "m0boy", "--core", "source", "--out", d] + (["--from-frame", str(ff)] if ff else [])
    if plat == "snes":   # references per recorder (docs/DESYNC.fr.md, memory recipes): native bsnes for lsnes, Wine EmuHawk, Snes9x state capture
        e = c["emu"]; refs = ROOT + "/output/desync-references"
        extra = (["--compat", "lsnes-v085", "--reference", ROOT + "/build/bsnes_native/bsnes-native"] if "lsnes" in e else
                 ["--compat", "bsnes-v087-randomized", "--reference", refs + "/bizhawk-2.5.2/EmuHawk.exe"] if "BizHawk" in e else
                 ["--reference", refs + "/snes9x-1.43-rr/snes9x-state-capture", "--allow-unpinned-reference"])
        cmd = [ROOT + "/build/deepeel", "desync", "run", "--platform", "snes", "--rom", R + "/" + rom, "--movie", c["file"], "--movie-id", c["id"],
               "--frames", str(frames), "--out", d] + extra + (["--from-frame", str(ff)] if ff else [])
    if plat == "pce": cmd += ["--source-driver", DRIVER]   # GB/GBC: integrated BizHawk path, no Python driver
    env = dict(os.environ, SDL_AUDIODRIVER="dummy", TMPDIR=ROOT + "/output/tmp", DEEPEEL_SOURCE_EMU=c.get("raw", c["emu"]))
    try: p = subprocess.run(cmd, env=env, capture_output=True, text=True, timeout=1500)
    except subprocess.TimeoutExpired: return "timeout"
    try: rep = open(d + "/report.txt").read()
    except OSError: return "error: " + (p.stderr or p.stdout).strip().splitlines()[-1][:160] if (p.stderr or p.stdout).strip() else "error"
    m = re.search(r"(match \(\d+ frames\)|diverged \([^\n]*)", rep)
    return m.group(1) if m else "error: " + rep.strip()[:120]

def main():
    a = sys.argv[1:]
    if not a or a[0] not in ("list", "run"): sys.exit(__doc__)
    rows = inventory(); want = int(a[a.index("--want") + 1]) if "--want" in a else 2
    tries = int(a[a.index("--max-tries") + 1]) if "--max-tries" in a else 3
    frames = int(a[a.index("--frames") + 1]) if "--frames" in a else 3000
    plat = a[1] if len(a) > 1 and not a[1].startswith("--") else None
    byemu = collections.OrderedDict()
    for c in rows:
        if c["game"] in ROMS and (plat is None or ROMS[c["game"]][0] == plat or (plat == "gbc" and ROMS[c["game"]][0] == "gb" and c["sys"] == "GBC")):
            byemu.setdefault((c["sys"], c["emu"]), []).append(c)
    if a[0] == "list":
        for (s, e), cs in sorted(byemu.items()): print(s, e, len(cs), " ".join(c["id"] for c in cs[:6]))
        return
    done = collections.defaultdict(list)
    resf = OUT + "/results.jsonl"
    if os.path.exists(resf):
        for l in open(resf): r = json.loads(l); done[(r["sys"], r["emu"])].append(r)
    for (s, e), cs in sorted(byemu.items()):
        have = done[(s, e)]
        ok = lambda: sum(1 for r in have if r["result"].startswith("match")) >= want or sum(1 for r in have if not r["result"].startswith("error")) >= tries
        if ok(): continue
        for c in cs:
            if any(r["id"] == c["id"] for r in have): continue
            if ok(): break
            plat_, roms = ROMS[c["game"]]
            res = "error: no ROM"
            for rom in roms:
                if not os.path.exists(R + "/" + rom): continue
                res = run_case(plat_, rom, c, frames)
                if res.startswith("diverged") and film_starts_from_savestate(c["file"]): res = "error: the film starts from a savestate, cold start cannot match"
                if res.startswith("diverged") and film_rom_mismatch(c["file"], R + "/" + rom): res = "error: ROM SHA1 differs from the film header, divergence not attributable"
                for fb in (1000, 400, 150):
                    if "capture window" not in res: break
                    res = run_case(plat_, rom, c, fb)
                if not res.startswith("error"): break
            rec = {"sys": s, "emu": e, "id": c["id"], "game": c["game"], "title": c["title"], "frames": frames, "result": res}
            have.append(rec); open(resf, "a").write(json.dumps(rec, ensure_ascii=False) + "\n"); print(rec, flush=True)

main()
