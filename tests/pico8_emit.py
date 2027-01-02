"""Compare the C of the new PICO-8 chain (p8n) with the precise C of p8c.

Both run the same runtime: each scenario must give the same DSY4 domains, with
and without forced collections and across a save state. Each side brings its own
all() and foreach(): p8c the ones of femto8, p8n its own.
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tests")]
from pico8_baseline import GEN, INPUT, WORK
from pico8_capture import build
from pico8_compare import verify
from pico8_synthetic import scenarios

GENERATED = ("p8_gen.c", "p8_cart.c", "p8_gen_config.h")
HEADER = "pico-8 cartridge // http://www.pico-8.com\nversion 8\n__lua__\n"

# Metamethods that change the variables of the code that triggers them, results
# and arguments of every shape, cells created anew at each turn of a loop.
SEMANTICS = """function _init()
 n=0 log=""
end
function many(...) return ... end
function count(...) return select("#",...),... end
function tail(a,...) if a>0 then return tail(a-1,...) end return ... end
function _draw()
 n+=1
 local x,y=1,2
 local function bump() x+=1 y+=10 return x end
 local mt={__add=function(a,b) bump() return x+y end,
  __index=function(t,k) bump() return k end,
  __newindex=function(t,k,v) bump() rawset(t,k,v+x) end,
  __lt=function(a,b) bump() return x>y end,
  __le=function(a,b) bump() return x<y end,
  __eq=function(a,b) bump() return true end,
  __concat=function(a,b) bump() return "c"..x end,
  __len=function() bump() return x end,
  __unm=function() bump() return y end,
  __call=function(self,a) bump() return a,x,y end}
 local o=setmetatable({},mt)
 local p=setmetatable({},mt)
 r1=x+(o+1)+x
 r2=o[x]+x
 o[x]=y
 r3=o[x]
 r4=(o<p) and x or y
 r5=(o>=p) and x or y
 r6=(o==p) and x or y
 r7=x..o..y
 r8=#o+x
 r9=-o+x
 a1,a2,a3=o(x)
 m={many(1,2,3),many(4,5,6)}
 q={count(many(nil,2,nil))}
 s={tail(3,x,y,many(7,8))}
 k=select(-1,many(9,n))
 local fs={}
 for i=1,3 do
  local v=i*n
  fs[i]=function() v+=1 return v end
 end
 t1=fs[1]()+fs[2]()+fs[3]()
 for i=n%3,3,0.75 do t1+=i end
 for i=5,n%4,-2 do t1+=i end
 local w=0
 while w<5 do
  local z=w
  fs[w+1]=function() z+=1 return z end
  w+=1
  if (z==3) goto out
 end
 ::out::
 t2=fs[1]()+fs[w]()
 local u,v,w2=x,y,x
 u,v,w2=v,w2,u
 t3=u*100+v*10+w2
 t4=#{many()}+#{many(1,2)}
 t5={[x]=y,many(x,y),x,many(y,x)}
 local obj={v=n,get=function(self,d) return self.v+d end}
 t6=obj:get(x)
 t7=(n&7)|(n^^3)|(n<<2)|(n>>1)|(n>>>1)|(n<<>3)|(n>><3)
 t8=n\\3+n%5+n/7+n^2
 pset(n%128,0,(r1+t1+t2+t3+t6)%16)
end
__gfx__
"""

# Coroutines suspended in the middle of loops, calls and metamethods, whose
# frames hold open upvalues that the resumer also reads and writes.
COROUTINES = """function gen(a,...)
 local total,extra=a,{...}
 local function add(v) total+=v end
 for i=1,3 do
  local got=yield(total,i)
  add(got or i)
  local inner=function() return total+i end
  yield(inner())
  add(inner())
 end
 local mt={__index=function(t,k) local r=yield("index",k) add(r or 1) return total end,
  __newindex=function(t,k,v) yield("newindex",k) rawset(t,k,total+v) end}
 local o=setmetatable({},mt)
 total+=o.field
 o.other=total
 total+=o.other+o[total%7]
 for k,v in pairs(extra) do add(v) yield(k,v) end
 return total,#extra
end
function _init() n=0 end
function _draw()
 n+=1
 if n%40==1 then
  co=cocreate(gen)
  ok,r1,r2=coresume(co,n,1,2,3)
 elseif costatus(co)=="suspended" then
  ok,r1,r2=coresume(co,n%5)
 else
  ok,r1,r2=costatus(co),0,0
 end
 shown=tostr(ok)..":"..tostr(r1)..":"..tostr(r2)
 cls(n%16)
 print(shown,0,0,7)
end
__gfx__
"""

# The cartridge handles "_ENV" itself: its globals live in a table.
ENVIRONMENT = """base=1
function with(t,f)
 local _ENV=setmetatable(t,{__index=_ENV})
 f(_ENV)
end
function _init()
 n=0 names={"a","b"} a=1 b=2
end
function _draw()
 n+=1
 with({x=n,y=2},function(_ENV) x+=y+base z=x end)
 local function get(k) return _ENV[k] end
 _ENV[names[n%2+1]]+=get("base")
 local s={}
 with(s,function(e) q=n r=e.q+a+b end)
 last=s.r
 cls(last%16)
 local function swap()
  local _ENV={v=n}
  return v
 end
 pset(swap()%128,1,7)
end
__gfx__
"""


# all() and foreach(): deletions under the iteration, holes, equal neighbours,
# strings, nil, and a function that yields from inside foreach().
ITERATION = """function _init() n=0 end
function run(t)
 local out=""
 foreach(t,function(v)
  out=out..tostr(v)..","
  if v%2==0 then del(t,v) end
  yield(v)
 end)
 for v in all(t) do out=out.."|"..tostr(v) end
 return out
end
function _draw()
 n+=1
 if n%24==1 then
  local t={1,2,3,4,4,5,6,8}
  t[n%7+1]=nil
  co=cocreate(function() done=run(t) end)
  local s=""
  for c in all("ab"..n) do s=s..c.."." end
  for v in all(nil) do s=s.."?" end
  foreach({},print)
  foreach(nil,print)
  last=s
 end
 local ok,v=coresume(co)
 if n%24==23 then
  local u={} for i=1,6 do add(u,i) end
  for v in all(u) do del(u,v) last=last..v end
  last=last.."/"..#u
 end
 cls() print(tostr(ok)..tostr(v),0,0,7) print(done,0,8,7) print(last,0,16,7)
end
__gfx__
"""


def semantics():
    for name, body in (("semantics", SEMANTICS), ("coroutines", COROUTINES),
                       ("environment", ENVIRONMENT), ("iteration", ITERATION)):
        yield name, HEADER + body, [("base", 300, "")]


def quiet(cmd, **options):
    result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                            text=True, timeout=300, **options)
    if result.returncode:
        raise ValueError(f"{Path(cmd[0]).name}: {result.stdout.strip()[-2000:]}")
    return result.stdout


def projects(folder, cart):
    """The precise project of p8c, and its copy with the files of p8n."""
    old, new = folder / "old/game", folder / "new/game"
    old.parent.mkdir(parents=True)
    quiet([GEN, cart, "--target", "desktop", "--meta-precise", "-o", old], cwd=old.parent)
    shutil.copytree(old, new)
    for name in GENERATED:
        (new / "src" / name).unlink()
    quiet([GEN.with_name("p8n"), cart, "-o", new / "src"])
    return old, new


def check(folder, name, source, cases, stress):
    folder.mkdir()
    png = not isinstance(source, str) and source.name.endswith(".png")
    cart = folder / (name + (".p8.png" if png else ".p8"))
    cart.write_text(source) if isinstance(source, str) else shutil.copy(source, cart)
    old, new = projects(folder, cart)
    lib, deepeel = ROOT / "build/desync/libdsy4.a", ROOT / "build/deepeel"
    failures = []
    for gc in (False, True) if stress else (False,):
        exes = []
        for project in (old, new):
            work = project.parent / ("stress" if gc else "plain")
            work.mkdir()
            exes.append(build(work, project, None, lib, gc_stress=gc, opaque_frames=True))
        for case, frames, inputs in cases:
            # forced collections are slow: a shorter run covers them
            frames = min(frames, 120) if gc else frames
            for restore in (0, frames // 3):
                label = f"{name}/{case}{'/gc' if gc else ''}{'/restore' if restore else ''}"
                traces = []
                try:
                    for exe, side in zip(exes, ("old", "new")):
                        trace = folder / f"{side}.dsy"
                        quiet([exe, cart, trace, str(frames), inputs, str(restore)], cwd=folder)
                        traces.append(trace)
                    verify(deepeel, *traces, frames)
                    print("same", label, flush=True)
                except (ValueError, subprocess.TimeoutExpired) as exc:
                    failures.append(label)
                    print("DIFF", label, exc, flush=True)
                    for trace in traces:
                        trace.rename(folder / f"{label.replace('/', '-')}-{trace.name}")
    return failures


def cost(folder, name, source, cases):
    """Mean game instructions per frame of precise p8c, specialized p8c and p8n."""
    folder.mkdir()
    png = not isinstance(source, str) and source.name.endswith(".png")
    cart = folder / (name + (".p8.png" if png else ".p8"))
    cart.write_text(source) if isinstance(source, str) else shutil.copy(source, cart)
    precise, new = projects(folder, cart)
    fast = folder / "fast/game"
    fast.parent.mkdir()
    quiet([GEN, cart, "--target", "desktop", "-o", fast], cwd=fast.parent)
    lib, deepeel = ROOT / "build/desync/libdsy4.a", ROOT / "build/deepeel"
    exes = {}
    for side, project in (("precise", precise), ("fast", fast), ("new", new)):
        work = project.parent / "count"
        work.mkdir()
        exes[side] = build(work, project, None, lib, instructions=True, opaque_frames=True)
    for case, frames, inputs in cases:
        means = {}
        for side, exe in exes.items():
            trace = folder / f"{side}.dsy"
            out = quiet([exe, cart, trace, str(frames), inputs, "0"], cwd=folder)
            rows = [line.split() for line in out.splitlines()]
            rows = [r for r in rows if len(r) == 4 and all(w.isdigit() for w in r)]
            if len(rows) != frames:
                raise ValueError(f"{side}: {len(rows)} counter rows for {frames} frames")
            means[side] = sum(int(r[1]) for r in rows) / frames
        verify(deepeel, folder / "precise.dsy", folder / "new.dsy", frames)
        print(f"cost {name}/{case} precise {means['precise']:.0f} fast {means['fast']:.0f} "
              f"new {means['new']:.0f} new/fast {means['new'] / means['fast']:.3f}", flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("names", nargs="*", help="F0 scenarios to run (default: all)")
    parser.add_argument("--cart", type=Path, action="append", default=[], help="a local cartridge")
    parser.add_argument("--no-stress", action="store_true")
    parser.add_argument("--cost", action="store_true", help="count instructions instead")
    args = parser.parse_args()
    for key in list(os.environ):
        if key.startswith(("P8_", "DEEPEEL_DSY_")):
            del os.environ[key]
    out = Path(tempfile.mkdtemp(prefix="emit.", dir=WORK))
    print(out, flush=True)
    todo = [(name, source, cases) for name, source, cases in (*scenarios(), *semantics())
            if not args.names and not args.cart or name in args.names]
    todo += [(cart.name.split(".")[0], cart.resolve(), [("varied", 600, INPUT)])
             for cart in args.cart]
    failures = []
    for name, source, cases in todo:
        try:
            if args.cost:
                cost(out / name, name, source, cases)
            else:
                failures += check(out / name, name, source, cases, not args.no_stress)
        except (ValueError, subprocess.SubprocessError) as exc:
            failures.append(name)
            print("FAIL", name, exc, flush=True)
    print(f"{len(todo)} cartridges, {len(failures)} differences: {failures}")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
