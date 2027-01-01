#!/usr/bin/env python3
"""A state says which machine wrote it; Play refuses one made on another (no window);
with a second ROM, a campaign offers Play none of those states:  play_state_id.py DEEPEEL ROM [CAMPAIGN_ROM]"""
import glob, os, shutil, signal, struct, subprocess, sys, tempfile, time

exe, rom = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
campaign_rom = os.path.abspath(sys.argv[3]) if len(sys.argv) > 3 else None
MACHINE = "platform nes nes explore\nbios none\noptions \n"


def run(d, config, arguments, save=False):
    """One hands-on child until it shows frames (and writes its quick save) or refuses its state."""
    for name in ("f.frame", "log"):
        if os.path.exists(name):
            os.remove(name)
    shutil.rmtree("state", ignore_errors=True)
    os.mkdir("state")

    def pad(seq):
        with open("p.pad", "r+b" if os.path.exists("p.pad") else "wb") as f:
            f.write(struct.pack("<4I", 0, 0, seq, 0))

    pad(0)
    env = dict(os.environ, DEEPEEL_STATE_CONFIG=config, DEEPEEL_PLAY_SAVE=os.path.join(d, "quick.state"))
    with open("log", "wb") as log:
        child = subprocess.Popen(
            [exe, "nes", "explore", rom, "--jobs", "1", "--max-total", "1000000000", "--state-dir", "state",
             "--lean-state", "--no-frontier", "--live-frame", "f.frame", "--live-frame-ms", "1", "--observe",
             "--no-closure", "--no-tas-ckpt", "--random", "1", "--no-infer", "--no-spec", "--no-start-attract",
             "--pad-file", "p.pad"] + arguments, stdout=log, stderr=log, env=env)
    shown, end = False, time.time() + 20
    while time.time() < end and child.poll() is None:
        if os.path.exists("f.frame") and os.path.getsize("f.frame") >= 20:
            if not save:
                shown = True
                break
            pad(1)
            if os.path.exists("quick.state"):
                time.sleep(0.2)
                shown = True
                break
        time.sleep(0.02)
    if child.poll() is None:
        child.send_signal(signal.SIGINT)
    child.wait(20)
    with open("log", "rb") as f:
        return shown, f.read().decode(errors="replace")


def expect(what, ok, log):
    if not ok:
        raise SystemExit(f"{what}\n{log[-2000:]}")
    print("ok:", what)


def navigation(d):
    """The snapshots of the campaign directory and of its overflow disk, as Play's navigation lists them."""
    out, overflow = os.path.realpath(os.path.join(d, "campaign")), os.path.join(d, "overflow")

    def state(directory, name, refused=True):
        os.makedirs(directory, exist_ok=True)
        with open(os.path.join(directory, name + ".state"), "wb") as f:
            f.write(b"not a machine")
        if refused:
            with open(os.path.join(directory, f".id-{name}.state"), "w") as f:
                f.write("deepeel-state-id 1\nplatform other\n")

    state(f"{out}/data/x/snaps", "s5")
    state(f"{out}/data/x/snaps", "s6-1", refused=False)
    state(f"{out}/data/x/snaps", "s6-2", refused=False)   # another branch of the same game frame
    # made by this machine but with other peripherals, which only the player's machine can tell; and a shot, listed too
    with open(f"{out}/data/x/snaps/s8.png", "wb") as f:
        f.write(b"not a shot")
    with open(f"{out}/data/x/snaps/.id-s8.png", "w") as f:
        f.write("deepeel-state-id 1\nplatform gb\nbios none\noptions explore \nformat 0\npads 1 0 0\n")
    for who, owner in (("mine", out), ("other", "/elsewhere"), ("unmarked", None)):
        state(f"{overflow}/{who}/snaps", "s700")
        if owner:
            with open(f"{overflow}/{who}/campaign", "w") as f:
                f.write(owner + "\n")
    with open("script", "w") as f:
        f.write("4 tile 0\n8 key PageDown\n10 key Shift+PageDown\n12 key Escape\n14 close\n")
    env = dict(os.environ, DEEPEEL_NO_TAS="1", DEEPEEL_START_WAIT="0", DEEPEEL_CAMPAIGN_SCRIPT=os.path.abspath("script"),
               SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy", DEEPEEL_CAMPAIGN_TRACE=os.path.abspath("trace"))
    env.pop("DISPLAY", None)
    env.pop("WAYLAND_DISPLAY", None)
    log = subprocess.run([exe, campaign_rom, overflow, "--out", out, "--no-build", "--no-dasm", "--time", "30", "--unbounded"],
                         stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env, timeout=90).stdout.decode(errors="replace")
    expect("refused snapshots not offered, own overflow included", "play: 2 states not offered (other platform profile)" in log, log)
    expect("other peripherals leave the list once the player's machine has said its own",
           "play: 2 states not offered" in log and "play: 3 states not offered" in log, log)
    with open("trace") as f:
        walked = [line for line in f if '"play_nav"' in line]
    expect("Shift reaches the other branch of a frame", any('"state":"s6-1.state"' in l for l in walked[:1])
           and any('"state":"s6-2.state"' in l for l in walked[1:2]), "".join(walked) or log)
    expect("unmarked overflow not offered", "play: 1 states of unmarked overflow directories not offered" in log, log)


def asked(d):
    """A click on a running session asks for its state of now: what is said when there can be none, or it is refused."""
    for hook, said in (("refused", "play: the worker's state of now is refused: test"),
                       ("fork", "play: this worker follows forks, which show no image; using its latest snapshot")):
        out = os.path.join(d, "ask-" + hook)
        with open("script", "w") as f:
            f.write("2 tile 0\n8 key Escape\n10 close\n")
        env = dict(os.environ, DEEPEEL_NO_TAS="1", DEEPEEL_START_WAIT="0", DEEPEEL_CAMPAIGN_SCRIPT=os.path.abspath("script"),
                   DEEPEEL_TEST_ASK=hook, SDL_VIDEODRIVER="dummy", SDL_AUDIODRIVER="dummy")
        env.pop("DISPLAY", None)
        env.pop("WAYLAND_DISPLAY", None)
        log = subprocess.run([exe, campaign_rom, "--out", out, "--no-build", "--no-dasm", "--time", "30", "--unbounded"],
                             stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env, timeout=90).stdout.decode(errors="replace")
        expect("said on " + hook, said in log, log)


with tempfile.TemporaryDirectory(dir=os.path.dirname(rom)) as d:   # the build disk: a campaign needs free space
    os.chdir(d)
    shown, log = run(d, MACHINE, [], save=True)
    expect("quick save written", shown, log)
    with open(".id-quick.state") as f:
        described = f.read()
    expect("quick save described", described.startswith("deepeel-state-id 1\n") and MACHINE in described, described)
    resume = ["--from-state", os.path.join(d, "quick.state")]
    shown, log = run(d, MACHINE, resume)
    expect("same machine opens", shown and "not a state" not in log, log)
    for config, why in ((MACHINE.replace("bios none", "bios 0123"), "other BIOS"),
                        (MACHINE.replace("platform nes", "platform gb"), "other platform profile"),
                        (MACHINE.replace("options ", "options  --ntsc 1"), "other machine options"),
                        (MACHINE + "format 7\n", "other state format")):
        shown, log = run(d, config, resume)
        expect("refused: " + why, "not a state of this machine: " + why in log, log)
    with open(".id-quick.state", "w") as f:
        f.write("\n".join("pads 1 0 0" if l.startswith("pads ") else l for l in described.split("\n")))
    shown, log = run(d, MACHINE, resume)
    expect("refused: other peripherals", "not a state of this machine: other peripherals" in log, log)
    changed = "\n".join("version 0.0.1" if l.startswith("version ") else l for l in described.split("\n"))
    with open(".id-quick.state", "w") as f:
        f.write(changed)
    shown, log = run(d, MACHINE, resume)
    expect("another deepeel version still opens", shown and "not a state" not in log, log)
    with open(".id-quick.state", "w") as f:
        f.write("something else\n")
    shown, log = run(d, MACHINE, resume)
    expect("unreadable description refused", "not a state of this machine: unknown state description" in log, log)
    os.remove(".id-quick.state")
    shown, log = run(d, MACHINE.replace("bios none", "bios 0123"), resume)
    expect("old state without description stays usable", shown and "not a state" not in log, log)
    if campaign_rom:
        navigation(d)
        asked(d)
