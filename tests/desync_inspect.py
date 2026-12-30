import os
os.environ["DEEPEEL_DSY_SNAP"] = "1"   # these checks parse the plain per-record layout
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
sys.path.insert(0, str(Path(__file__).parent))
import dsy4


def record(frame, *blocks):
    encoded = bytearray(struct.pack("<IH", frame, len(blocks)))
    for name, data in blocks:
        name = name.encode("ascii")
        encoded += bytes([len(name)]) + name
        encoded += struct.pack("<I", len(data)) + data
    return encoded


def saturn_video(executable, root):
    regs = bytearray(512)
    for address, value in [(0, 0x8001), (0xe0, 0x20), (0xf0, 7)]:
        struct.pack_into(">H", regs, address, value)
    fb = bytearray(0x40000)
    blocks = [("vdp2reg", regs), ("cram", bytes(4096)), ("vram", bytes(0x80000))]
    capture = root / "video.dsy"
    data = b"DSY2" + record(10, *blocks, ("vdp1display", fb))
    struct.pack_into(">H", fb, 2 * (512 * 3 + 350), 0x801f)
    capture.write_bytes(dsy4.wrap(data + record(11, *blocks, ("vdp1display", fb))))
    ref = root / "ref.ppm"
    rgb = bytearray(352 * 226 * 3)
    rgb[3 * (352 * 4 + 350)] = 248
    header = b"P6\n352 226\n255\n"
    ref.write_bytes(header + rgb)

    def run(first, last, success=True, extra=()):
        p = subprocess.run([executable, "desync", "saturn-video", capture, str(first), str(last),
                            ref, "--crop-y", "1", "--align", *extra], capture_output=True, text=True)
        assert (p.returncode == 0) == success, (p.stdout, p.stderr)
        return p.stdout if success else p.stderr

    result = run(10, 11)
    assert "best_frame=11 rmse=0.0000 measured=2" in result, result
    assert "bg_pixels=0 vdp1_pixels=1" in result, result
    assert "rgb_low3=0 ref_low3=0" in result, result
    rgb[3 * (352 * 4 + 350)] = 255
    rgb[0] = 1  # Cropped border must not contribute.
    ref.write_bytes(header + rgb)
    assert "rgb_low3=0 ref_low3=1" in run(11, 11)
    rgb[0] = 0
    rgb[3 * (352 * 4 + 350)] = 248
    ref.write_bytes(header + rgb)
    assert "candidate_box=350,3-350,3" in result, result
    assert "intersection=0 dx=0 dy=0 aligned_intersection=0 iou=0.000000" in run(10, 10)
    assert "no frames" in run(12, 12, False)
    rgb.reverse()
    ref.write_bytes(header + rgb)
    assert "dx=-349 dy=217 aligned_intersection=1 iou=1.000000" in run(11, 11)
    capture.write_bytes(dsy4.wrap(b"DSY2" + record(11, *blocks)))
    assert "vdp1display" in run(11, 11, False)
    # Opaque black NBG0 becomes red with offset B, except under the sprite.
    for address, value in [(0x20, 0x101), (0xf8, 1), (0x110, 1), (0x112, 1), (0x11a, 64)]:
        struct.pack_into(">H", regs, address, value)
    capture.write_bytes(dsy4.wrap(b"DSY2" + record(11, *blocks, ("vdp1display", fb))))
    rgb.reverse()
    ref.write_bytes(header + rgb)
    result = run(11, 11)
    assert "CLOFEN=01 CLOFSL=01 COBR=0040 no_bg_offset=0.0000 offset_pixels=78847" in result, result
    # Freeze only CRAM. The donor has no sprite, the target has a red one.
    struct.pack_into(">H", regs, 0x110, 0)
    donor = record(8, ("cram", b"\x00\x1f" + bytes(4094)))
    capture.write_bytes(dsy4.wrap(b"DSY2" + donor + record(11, *blocks, ("vdp1display", fb))))
    assert "rmse=0.0000" in run(11, 11)
    fixed = run(11, 11, extra=("--cram-frame", "8"))
    assert "cram_frame=8" in fixed and "bg_pixels=78847" in fixed, fixed
    assert "invalid cram" in run(11, 11, False, ("--cram-frame", "9"))
    assert "usage" in run(11, 11, False, ("--cram-frame", "12"))
    ref.write_bytes(header)
    assert "P6" in run(11, 11, False)


def movie_prefix(executable, root):
    streams = ["local.dsy", "source.dsy"]
    track = {"m0boy": streams[0], "source": streams[1], "domains": ["wram"],
             "movie": {"path": "fixture.bk2"}, "anchor": "movie-frame-end"}
    manifest = {"version": 2, "initial_state": "movie", "metadata": {"frames": 100},
                "tracks": [track], "drivers": [{"stream": name} for name in streams]}
    for platform, frames, stride, expected in (
        ("neogeo", [1, 2, 3], 1, 1),
        ("md", list(range(1, 57)), 1, 55),
        ("md", [54, 55, 56], 1, None),
        ("neogeo", [1, 3, 5], 2, None),
        ("md", [1, 2], 4, 2),
    ):
        manifest.update(platform=platform, first_frame=frames[0], last_frame=frames[-1],
                        sample_every=stride)
        (root / "manifest.json").write_text(json.dumps(manifest))
        bad = expected or frames[1]
        for side, name in enumerate(streams):
            data = b"".join(record(f, ("wram", bytes([side if f == bad else 0]))) for f in frames)
            (root / name).write_bytes(dsy4.wrap(b"DSY2" + data))
        result = subprocess.run([executable, "desync", "inspect", root], capture_output=True)
        assert result.returncode == 1, result
        pair, = json.loads((root / "report.json").read_text())
        assert pair["frame_a"] == bad and pair["first_movie_divergence"] == expected, pair
        assert ("First movie divergence" in (root / "report.txt").read_text()) == (expected is not None)


def main(executable, fixtures_directory):
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        movie_prefix(executable, root)
        saturn_video(executable, root)
        first = record(1, ("wram", b"abc"))
        second = record(2, ("wram", b"def"))
        fixtures = {
            "base": first + second,
            "same": first + second,
            "different": first + record(2, ("wram", b"d!f")),
            "wrong_size": first + record(2, ("wram", b"defg")),
            "missing": first + record(2, ("vram", b"def")),
            "extra": first + record(2, ("wram", b"def"), ("vram", b"g")),
            "truncated": first + second,   # cut after the wrap, below
            "shifted": first + record(3, ("wram", b"def")),
            "short": first,
            "duplicate": first + record(2, ("wram", b"def"), ("wram", b"def")),
            "empty": b"",
            "no_domains": first + record(2),
        }
        for name, data in fixtures.items():
            capture = dsy4.wrap(b"DSY2" + data)
            (root / name).write_bytes(capture[:-1] if name == "truncated" else capture)
        # the comparator names the first differing event of an "events" block
        ev = lambda clock, kind, pc: struct.pack("<IIII", clock, kind, pc, 0)
        (root / "ev_a").write_bytes(dsy4.wrap(b"DSY1" + record(1, ("events", ev(5, 1, 0x100)))))
        (root / "ev_b").write_bytes(dsy4.wrap(b"DSY1" + record(1, ("events", ev(5, 4, 0x104)))))
        out = subprocess.run([executable, "desync", str(root / "ev_a"), str(root / "ev_b")], text=True, capture_output=True).stdout
        assert "event #0 A: irq" in out and "event #0 B: reg" in out, out

        def inspect(exit_code, *names):
            result = subprocess.run(
                [executable, "desync", "inspect", "--json", root / "base",
                 *(root / name for name in names)],
                text=True, capture_output=True, check=False,
            )
            assert result.returncode == exit_code, result
            return json.loads(result.stdout)

        same, different = inspect(1, "same", "different")
        assert same["status"] == "match" and same["matched"] == 2, same
        assert different == {
            "reference": 0, "candidate": 2, "status": "diverged",
            "matched": 1, "frame_a": 2, "frame_b": 2,
            "domain": "wram", "offset": 1, "value_a": 101, "value_b": 33,
            "diff_bytes": 1, "domains": ["wram"],
        }, different
        # a mask, several diverging domains, and the persistence verdict
        third, fourth = record(3, ("wram", b"ghi")), record(4, ("wram", b"jkl"))
        base4 = first + second + third + fourth
        multi = record(1, ("wram", b"abc"), ("vram", b"xy"))
        (root / "mbase").write_bytes(dsy4.wrap(b"DSY2" + multi + record(2, ("wram", b"def"), ("vram", b"xy"))))
        (root / "mdiff").write_bytes(dsy4.wrap(b"DSY2" + multi + record(2, ("wram", b"dXZ"), ("vram", b"xQ"))))
        (root / "b4").write_bytes(dsy4.wrap(b"DSY2" + base4))
        (root / "sustained").write_bytes(dsy4.wrap(b"DSY2" + first + record(2, ("wram", b"d!f")) + record(3, ("wram", b"g!i")) + record(4, ("wram", b"j!l"))))
        (root / "transient").write_bytes(dsy4.wrap(b"DSY2" + first + record(2, ("wram", b"d!f")) + third + fourth))

        def run(base, other, *extra):
            result = subprocess.run([executable, "desync", "inspect", "--json", *extra, root / base, root / other],
                                    text=True, capture_output=True, check=False)
            return json.loads(result.stdout)[0]
        wide = run("mbase", "mdiff")
        assert wide["diff_bytes"] == 3 and wide["domains"] == ["wram", "vram"], wide
        masked = run("mbase", "mdiff", "--ignore", "wram:1-2")
        assert masked["domain"] == "vram" and masked["diff_bytes"] == 1, masked
        assert run("mbase", "mdiff", "--ignore", "wram:1-2", "--ignore", "vram:1-1")["status"] == "match"
        assert run("b4", "sustained", "--sustain", "3")["persistence"] == "sustained"
        healed = run("b4", "transient", "--sustain", "3")
        assert healed["persistence"] == "transient" and healed["healed_frame"] == 3, healed
        assert "sustained_frame" not in healed, healed   # never differs again
        (root / "late").write_bytes(dsy4.wrap(b"DSY2" + first + record(2, ("wram", b"d!f")) + third + record(4, ("wram", b"j!l")) + record(5, ("wram", b"m!o")) + record(6, ("wram", b"p!r"))))
        (root / "b6").write_bytes(dsy4.wrap(b"DSY2" + first + second + third + fourth + record(5, ("wram", b"mno")) + record(6, ("wram", b"pqr"))))
        late = run("b6", "late", "--sustain", "3")
        assert late["persistence"] == "transient" and late["sustained_frame"] == 4 and late["sustained_offset"] == 1, late
        assert "persistence" not in run("b4", "sustained")

        cases = {
            "wrong_size": "domain_size_mismatch",
            "missing": "domain_missing_in_b",
            "extra": "domain_missing_in_a",
            "truncated": "invalid_stream",
            "shifted": "unaligned",
            "short": "unaligned",
            "duplicate": "invalid_stream",
            "empty": "unaligned",
            "no_domains": "no_domains",
        }
        results = inspect(2, *cases)
        assert [r["status"] for r in results] == list(cases.values()), results

        for command, rom, ram_size in (
            (["nes", "explore"], "fix_nes_branch.nes", 0x800),
            (["z80", "explore", "sms"], "fix_z80_branch.sms", 0x2000),
            (["pce", "explore"], "fix_pce_branch.pce", 0x2000),
        ):
            snapshot = root / rom
            result = subprocess.run(
                [executable, *command, fixtures_directory / rom,
                 "--dsy-boot", "3", snapshot],
                text=True, capture_output=True, check=False,
                env={**os.environ, **dsy4.ENV},
            )
            assert result.returncode == 0, result
            frame, blocks = dsy4.read(snapshot.read_bytes())[0]
            assert frame == 1 and blocks
            assert blocks[0][0] == "wram"   # the work RAM leads; a machine may declare more areas
            assert len(blocks[0][1]) == ram_size



if __name__ == "__main__":
    main(sys.argv[1], Path(sys.argv[2]))
