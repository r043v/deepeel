"""Check static site attribution and native DSY4 equivalence on Linux."""
from collections import Counter
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from pico8_baseline import CART, GEN
from pico8_capture import build


def check_allocations(report, rows, extra):
    totals = {}
    attributed = {}
    for line in report.splitlines():
        if not line.startswith("ALLOC "):
            continue
        _, scope, *fields = line.split()
        index, kind, count, size = map(int, fields)
        assert 1 <= kind <= 7 and count > 0 and size > 0
        if scope == "total":
            totals[kind] = (count, size)
            continue
        if scope == "site":
            assert int(rows[index][5]) > 0
            if kind in (1, 7):
                assert rows[index][3] == "CONCAT"
        else:
            assert scope == "outside"
        n, b = attributed.get(kind, (0, 0))
        attributed[kind] = (n + count, b + size)
    print("allocations (blocks, bytes)", totals)
    assert totals == attributed
    assert totals[2][0] == (2 if extra else 1)
    assert totals[3][0] == totals[4][0] == 1
    assert totals[6][0] > 1
    if extra:
        assert set(totals) == set(range(1, 8))
        assert totals[1][0] == 1 and totals[7] == (1, 3)
        assert totals[5][0] >= 2


def check_gc(report, rows, interval, gc_stress):
    count, = [int(s.split()[1]) for s in report.splitlines() if s.startswith("GC_COUNT ")]
    attributed = [0, 0, 0]
    for line in report.splitlines():
        if not line.startswith("GC "):
            continue
        _, scope, index, *fields = line.split()
        values = list(map(int, fields))
        if scope == "total":
            totals = values
            continue
        if scope == "site":
            assert int(rows[int(index)][5]) and not values[0]
        else:
            assert scope == "outside"
        for i, value in enumerate(values):
            attributed[i] += value
    print("GC periodic, pressure, stress", totals, "runtime", count)
    assert totals == attributed and sum(totals) == count
    periodic, pressure, stress = totals
    assert periodic == (600 // interval if interval else 0)
    assert bool(stress) == gc_stress
    if not interval:
        assert pressure > 0


def check_paths(report, rows):
    seen = set()
    totals = Counter()
    for line in report.splitlines():
        if not line.startswith("PATH "):
            continue
        _, index, path, hits = line.split()
        i = int(index)
        assert i not in seen and hits == rows[i][5]
        seen.add(i)
        totals[path] += int(hits)
    # All TABUP instructions in mixed access globals directly.
    ops = {"GETTABLE", "SETTABLE", "SETLIST", "ADD", "SUB", "MOD", "CALL", "CONCAT"}
    assert seen == {i for i, row in enumerate(rows) if row[3] in ops}
    print("paths", len(seen), sum(totals.values()), totals)
    assert totals["call"] == 3001 and totals["numeric"] == 3000
    assert totals["read"] == 600 and totals["read_string"] > 0
    assert totals["write"] == 2402


def check_cart(extra, interval=10, gc_stress=False):
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        cart = folder / "mixed.p8"
        source = CART.replace(" step=counter(0)", ' local extra={1,2,"a".."b"}\n step=counter(0)') if extra else CART
        if not interval:
            source = CART.replace(" t.v=btn", ' local extra={1,2,"a"..t.x}\n t.v=btn')
        cart.write_text(source)
        project = folder / "game"
        subprocess.run([GEN, cart, "--target", "desktop", "-o", project], check=True)
        expected = []
        for line in (project / "src/p8_gen.c").read_text().splitlines():
            if match := re.match(r"static int f(\d+)\(.*\) \{", line):
                proto = int(match[1])
                pc = 0
            if match := re.search(r"/\* (\d+) (\w+) \d+ \d+ \d+ \*/", line):
                assert int(match[1]) == pc and f"P8_HIT({len(expected)});" in line
                expected.append((f"f{proto}", str(proto), str(pc), match[2]))
                pc += 1
        for profile, name in [(False, "base"), (True, "profile")]:
            exe = build(folder, project, None, ROOT / "build/desync/libdsy4.a",
                        profile=profile, gc_stress=gc_stress)
            symbols = subprocess.check_output(["nm", exe], text=True).split()
            for symbol in ("p8_sites", "p8_hits", "p8_site_stats", "p8_current_site", "p8_total", "p8_outside"):
                assert (symbol in symbols) == profile
            run = subprocess.run([exe, cart, folder / name, "600", "30:16:10", "0", str(interval)],
                                 check=False, text=True, stderr=subprocess.PIPE)
            assert run.returncode == 0, run.stderr
        subprocess.run([ROOT / "build/deepeel", "desync", folder / "base", folder / "profile"],
                       check=True)
        rows = [s.split()[1:] for s in run.stderr.splitlines() if s.startswith("SITE ")]
        totals, = [s.split()[1:] for s in run.stderr.splitlines() if s.startswith("TOTAL ")]
        lookups, collisions, outside, outside_collisions, restored = map(int, totals)
        print("lookups, collisions, outside, outside collisions, restored:", *totals)
        assert restored and lookups > 0 and collisions > 0
        assert sum(int(r[6]) for r in rows) + outside == lookups
        assert sum(int(r[7]) for r in rows) + outside_collisions == collisions
        assert all(not int(r[6]) or int(r[5]) for r in rows)
        assert any(r[3] == "GETTABLE" and int(r[6]) == 600 for r in rows)
        assert any(r[3] == "SETTABLE" and int(r[6]) >= 600 for r in rows)
        assert expected and [tuple(r[:4]) for r in rows] == expected
        check_gc(run.stderr, rows, interval, gc_stress)
        check_paths(run.stderr, rows)
        if not interval:
            return
        check_allocations(run.stderr, rows, extra)
        lines = source.split("__lua__\n")[1].split("__gfx__")[0].splitlines()
        assert all(1 <= int(r[4]) <= len(lines) for r in rows)
        entries = [(r[0], lines[int(r[4])-1], int(r[5])) for r in rows if r[2] == "0"]
        calls, = [list(map(int, s.split()[1:])) for s in run.stderr.splitlines()
                  if s.startswith("CALLS ")]
        total, runtime = calls[:4], calls[4:]
        print("direct Lua, indirect Lua, direct native, indirect native", total, runtime)
        assert runtime == [1, 1201, 0, 0]  # main, init, update and draw
        assert total == [1, 1802, 0, 2400]
        assert sum(total[:2]) == sum(n for _, _, n in entries)
        for i in range(4):
            assert sum(int(r[8+i]) for r in rows) + runtime[i] == total[i]
        for r in rows:
            expected_calls = int(r[5]) if r[3] in ("CALL", "TAILCALL", "TFORCALL") else 0
            assert sum(map(int, r[8:])) == expected_calls
        primitives = [lines[int(r[4])-1].strip() for r in rows if int(r[11]) == 600]
        assert len(primitives) == 4
        for name in ("btn", "cls", "rectfill", "pset"):
            assert any(name + "(" in line for line in primitives)
        print(entries)
        assert sorted(n for _, _, n in entries) == [1, 1, 1, 600, 600, 600]
        assert any("cls(1)" in line and n == 600 for _, line, n in entries)
        print(len(rows), "sites,", sum(int(r[5]) for r in rows), "hits")


def check_routes():
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        cart = folder / "routes.p8"
        header = "pico-8 cartridge // http://www.pico-8.com\nversion 41\n__lua__\n"
        cart.write_text(header + "function _update() local x=1 x=x+2 result=x end\n")
        probe_dir = folder / "probe"
        probe_dir.mkdir()
        probe = subprocess.run([GEN.parent / "p8c", cart, "-o", probe_dir], check=True,
                               text=True, stderr=subprocess.PIPE)
        assert ", 1 operations on known numbers" in probe.stderr
        assert (probe_dir / "p8_gen.c").read_text().count("fix32_add(") == 1

        # A shared receiver, a fusion failing after two reads, an inline
        # native taking both branches and three rejected elements per frame.
        cart.write_text(header + """
function make()
 local obj={x=1,y=2}
 obj.first=function() return obj.x end
 obj.second=function() return obj.y end
 return obj
end
o=make()
list={{x=1,y=1},{x=2,y=1},{x=3,y=1},{x=4,y=1}}
function _update()
 if o.x+o.y<5 then result=1 end
 a=abs(o.x)
 for i=1,4 do
  local t=list[i]
  if t.x>3 and t.x<9 then result=t.x end
 end
 o.x="1"
end
""")
        for mode in ("fast", "precise"):
            project = folder / mode
            opts = ["--meta-precise"] if mode == "precise" else []
            subprocess.run([GEN, cart, "--target", "desktop", "-o", project, *opts], check=True)
            gen = (project / "src/p8_gen.c").read_text()
            assert ("p8_tab_methods(" in gen) == (mode == "fast")
            exe = build(folder, project, None, ROOT / "build/desync/libdsy4.a", profile=True)
            run = subprocess.run([exe, cart, folder / (mode + ".dsy"), "2", "", "0"],
                                 check=True, text=True, stderr=subprocess.PIPE)
            rows = [line.split() for line in run.stderr.splitlines()]
            routes = {int(r[1]): tuple(map(int, r[2:])) for r in rows if r[0] == "ROUTE"}
            paths = {int(r[1]): int(r[3]) for r in rows if r[0] == "PATH"}
            hits = [int(r[6]) for r in rows if r[0] == "SITE"]
            for i, count in paths.items():
                fused, _, _, native, _, _ = routes.get(i, (0,) * 6)
                assert count + fused + native == hits[i]
            if mode == "fast":
                assert any(f == t == 1 for f, _, t, *_ in routes.values()), routes
                assert any(r[3:5] == (1, 1) for r in routes.values())
                assert sum(r[5] for r in routes.values()) == 6, routes
            else:
                assert not routes
        subprocess.run([ROOT / "build/deepeel", "desync", folder / "fast.dsy",
                        folder / "precise.dsy"], check=True)


if __name__ == "__main__":
    check_routes()
    check_cart(False)
    check_cart(True)
    check_cart(False, interval=0)
    check_cart(False, gc_stress=True)
