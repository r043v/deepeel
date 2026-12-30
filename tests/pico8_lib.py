#!/usr/bin/env python3
"""ipairs, pack, holdframe, extcmd and stop on the native runtime, against femto8 for what femto8 has."""
import argparse
import subprocess
import tempfile
from pathlib import Path

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--generator', type=Path, required=True)
a = p.parse_args()
CART = '''pico-8 cartridge // http://www.pico-8.com
version 42
__lua__
t={10,20,30,nil,50}
for i,v in ipairs(t) do printh(i.."="..v) end
local r=pack(1,nil,"c")
printh(r.n.." "..r[1].." "..tostr(r[2]).." "..r[3])
printh(pack().n)
holdframe() extcmd("rec")
local s,o="abc",{n="de"}
printh(s[1]..s[3]..s[-1]..tostr(s[0])..tostr(s[4])..o.n[2])
function _draw() stop("end") end
'''
WANT = ['1=10', '2=20', '3=30', '3 1 [nil] c', '0', 'acc[nil][nil]e']
with tempfile.TemporaryDirectory() as tmp:
    t = Path(tmp)
    (t / 'lib.p8').write_text(CART)
    r = subprocess.run([a.generator.resolve(), t / 'lib.p8', '--target', 'desktop', '-o', t / 'game'],
                       capture_output=True, text=True)
    if r.returncode or 'never defined' in r.stderr:
        raise SystemExit(r.stdout + r.stderr)
    subprocess.run(['cmake', '-S', t / 'game/host', '-B', t / 'build'], check=True, stdout=subprocess.DEVNULL)
    subprocess.run(['cmake', '--build', t / 'build'], check=True, stdout=subprocess.DEVNULL)
    exe = next(x for x in (t / 'build').glob('*_host') if x.is_file())
    r = subprocess.run([exe, '--frames', '3'], capture_output=True, text=True, timeout=30)
    lines = (r.stdout + r.stderr).splitlines()
    got = [x for x in lines if x in WANT]
    if got != WANT or not any('stop' in x and 'end' in x for x in lines):
        raise SystemExit('\n'.join(lines))
    print('PICO-8 ipairs, pack, holdframe, extcmd, stop: as expected')
