"""rrect, rrectfill, tline and the tline registers, against femto8 over 600 frames."""
import argparse
import os
import subprocess
import sys
import tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]; sys.path.insert(0, str(ROOT / 'tools'))
from pico8_capture import build
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--generator', type=Path, required=True)
p.add_argument('--deepeel', type=Path, default=ROOT / 'build/deepeel')
p.add_argument('--lib', type=Path, default=ROOT / 'build/desync/libdsy4.a')
p.add_argument('--femto', type=Path, default=ROOT.parent / 'femto8')
a = p.parse_args()
env = {k: v for k, v in os.environ.items() if not k.startswith('DEEPEEL_DSY_')}
lib, femto, gen = a.lib.resolve(), a.femto.resolve(), a.generator.resolve()
def cart(fill_w):
    return '''pico-8 cartridge // http://www.pico-8.com
version 42
__lua__
n=0
for y=0,31 do for x=0,31 do sset(x,y,(x*3+y*5)%16) end end
for y=0,15 do for x=0,15 do mset(x,y,(x+y*2)%4) end end
function _draw()
 cls(1) camera(n%5-2,n%3-1) clip(2,3,120,118)
 for i=0,7 do
  rrect(i*15-3+n%4,2,6+i*2,5+i*3,i,8+i)
  rrectfill(i*15-2,50+n%6,%s,%s,i%%5,2+i)
 end
 fillp(0x5a5a) rrect(10,100,40,20,6,0x7c) rrectfill(60,100,%d,%d,8,0x2e) fillp()
 camera() clip()
 tline(0,80,127,80+n%9,0,n/32)
 tline(5,86,100,98,1,1,0.25,0.0625)
 tline(120,60,90,127,n/16,0,0,0.125)
 if n%%4>=2 then palt(0,false) palt(3,true) pal(5,12) end
 for i=0,7 do tline(0,88+i,127,88+i,0.5,(i+n)/8,1/6,0) end
 pal() palt()
 poke(0x5f38,2,2,1,1) tline(0,120,127,127,0,0,0.3,0.1) poke(0x5f38,0,0,0,0)
 n+=1
end
'''.replace('%%', '%').replace('%s,%s', fill_w[0]).replace('%d,%d', fill_w[1])
def run(exe, c, out):
    subprocess.run([exe, c, out, '600', '30:16:10', '0'], check=True, timeout=60, cwd=out.parent, env=env)
with tempfile.TemporaryDirectory() as tmp:
    t = Path(tmp)
    # femto8 draws rrectfill one pixel wider and taller than rrect: ask it for w-1, h-1
    nat, ref = t / 'nat.p8', t / 'ref.p8'
    nat.write_text(cart(('12+i,14+i*2', '50,22')))
    ref.write_text(cart(('11+i,13+i*2', '49,21')))
    subprocess.run([gen, nat, '--target', 'desktop', '-o', t / 'game'], check=True, stdout=subprocess.DEVNULL)
    f = build(t, t / 'game', femto, lib); run(f, ref, t / 'femto.dsy')
    n = build(t, t / 'game', None, lib); run(n, nat, t / 'nat.dsy')
    r = subprocess.run([a.deepeel.resolve(), 'desync', t / 'femto.dsy', t / 'nat.dsy', '--window', '1', '--domain', 'screen'], capture_output=True, text=True, env=env)
    if r.returncode or 'identical over 600 frame(s)' not in r.stdout:
        sys.exit(r.stdout + r.stderr)
    print('PICO-8 rrect, rrectfill, tline: femto8 identical over 600 frames')
