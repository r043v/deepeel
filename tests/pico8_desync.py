"""Integration test for P02. Requires the P01 generator and the DSY4 build."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from pico8_baseline import CART, GEN
from pico8_capture import build


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--generator", type=Path, default=GEN)
    parser.add_argument("--deepeel", type=Path, default=ROOT / "build/deepeel")
    parser.add_argument("--lib", type=Path, default=ROOT / "build/desync/libdsy4.a")
    parser.add_argument("--femto", type=Path, default=ROOT.parent / "femto8")
    args = parser.parse_args()
    env = {k: v for k, v in os.environ.items() if not k.startswith("DEEPEEL_DSY_")}
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        cart = folder / "mixed.p8"
        # Cyclic references, a shared object and an equal but distinct table.
        cart.write_text(CART.replace(" step=counter(0)", """ step=counter(0)
 root={a={},b={}}
 root.self=root
 root.alias=root.a""").replace(" t.x=step", """ if btn(5) then root.alias=root.b end
 if btn(0) then pal(1,2,1) end
 if btn(1) then rnd(1) end
 if btn(2) then sfx(0) end
 t.x=step""") + "__sfx__\n00080000" + "18070" * 32 + "\n")
        project = folder / "game"
        subprocess.run([args.generator, cart, "--target", "desktop", "-o", project], check=True)
        reference = build(folder, project, args.femto, args.lib)
        script = "30:16:10"

        def capture(exe, name, inputs=script, restore=0):
            path = folder / (name + ".dsy")
            subprocess.run([exe, cart, path, "600", inputs, str(restore)], check=True, env=env, timeout=30, cwd=folder)
            return path

        oracle = capture(reference, "femto")
        original = cart.read_text()
        header = CART.split("function counter")[0]
        draw = " cls(btn(4) and 8 or 1)\n pset(n%128,0,7)\n n+=1\n"
        cart.write_text(header + "n=0\nfunction _draw()\n" + draw + "end\n__gfx__\n")
        callbacks = capture(reference, "callbacks")
        cart.write_text(header + "n=0\nwhile true do\n" + draw + " flip()\nend\n__gfx__\n")
        explicit = capture(reference, "explicit")
        callback_cart = header + """function _init()
 cls(3)
 flip()
 n=0
end
function _update()
 n+=1
 cls(2)
 flip()
 n+=1
end
function _draw()
 cls(n%16)
 flip()
 cls(5)
end
__gfx__
"""
        cart.write_text(callback_cart)
        phases = capture(reference, "phases")
        # Each cycle shows creation, suspension and completion on separate frames.
        cart.write_text(header + """n=0
function _draw()
 cls(2+n%3)
 n+=1
end
__gfx__
""")
        expected_cycle = capture(reference, "expected_cycle")
        cart.write_text(header + """n=0
function worker(x)
 local saved=x+1
 local v=yield(9)
 return saved,v==nil
end
function _draw()
 local phase=n%3
 local color=0
 if phase==0 then
  co=cocreate(worker)
  if costatus(co)=="suspended" then color=2 end
 elseif phase==1 then
  local ok,v=coresume(co,n)
  if ok and v==nil and costatus(co)=="suspended" then color=3 end
 else
  local ok,x,empty=coresume(co,8)
  if ok and x==n and empty and costatus(co)=="dead" then color=4 end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        coroutine_cart = cart.read_text()
        coroutine_cycle = capture(reference, "coroutine_cycle")
        # Reuse the three-color witness for creation, completion and failed resume.
        cart.write_text(header + """n=0
function worker()
 return 7
end
function _draw()
 local phase=n%3
 local color=0
 if phase==0 then
  co=cocreate(worker)
  if costatus(co)=="suspended" then color=2 end
 elseif phase==1 then
  local ok,v=coresume(co)
  if ok and v==7 and costatus(co)=="dead" then color=3 end
 else
  local ok,msg=coresume(co)
  if ok==false and msg=="cannot resume dead coroutine" and costatus(co)=="dead" then color=4 end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        dead_cart = cart.read_text()
        dead_resume = capture(reference, "dead_resume")
        cart.write_text(header + """n=0
function child(x)
 if costatus(inner)~="running" or costatus(outer)~="normal" then return -1 end
 yield()
 if costatus(inner)~="running" or costatus(outer)~="normal" then return -2 end
 return x+1,x+2
end
function parent(x)
 local ok,v=coresume(inner,x)
 if not ok or v~=nil or costatus(inner)~="suspended" or costatus(outer)~="running" then return -3 end
 yield()
 local done,a,b=coresume(inner)
 if not done or costatus(inner)~="dead" or costatus(outer)~="running" then return -4 end
 return b,a
end
function _draw()
 local phase=n%3
 local color=0
 if phase==0 then
  inner=cocreate(child)
  outer=cocreate(parent)
  if costatus(inner)=="suspended" and costatus(outer)=="suspended" then color=2 end
 elseif phase==1 then
  local ok,v=coresume(outer,n)
  if ok and v==nil and costatus(inner)=="suspended" and costatus(outer)=="suspended" then color=3 end
 else
  local ok,a,b=coresume(outer)
  if ok and a==n+1 and b==n and costatus(inner)=="dead" and costatus(outer)=="dead" then color=4 end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        nested_cart = cart.read_text()
        nested_resume = capture(reference, "nested_resume")
        cart.write_text(header + """n=0
function child()
 if costatus(inner)~="running" or costatus(outer)~="normal" then return false end
 local ok,msg=coresume(outer)
 return ok==false and msg=="cannot resume non-suspended coroutine"
  and costatus(inner)=="running" and costatus(outer)=="normal"
end
function parent()
 if costatus(outer)~="running" or costatus(inner)~="suspended" then return false end
 local ok,msg=coresume(outer)
 if ok~=false or msg~="cannot resume non-suspended coroutine" then return false end
 if costatus(outer)~="running" or costatus(inner)~="suspended" then return false end
 yield()
 local done,checked=coresume(inner)
 return done and checked and costatus(outer)=="running" and costatus(inner)=="dead"
end
function _draw()
 local phase=n%3
 local color=0
 if phase==0 then
  outer=cocreate(parent)
  inner=cocreate(child)
  if costatus(outer)=="suspended" and costatus(inner)=="suspended" then color=2 end
 elseif phase==1 then
  local ok,v=coresume(outer)
  if ok and v==nil and costatus(outer)=="suspended" and costatus(inner)=="suspended" then color=3 end
 else
  local ok,checked=coresume(outer)
  if ok and checked and costatus(outer)=="dead" and costatus(inner)=="dead" then color=4 end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        active_cart = cart.read_text()
        active_resume = capture(reference, "active_resume")
        # Level zero keeps the error message independent of the source location.
        cart.write_text(header + """n=0
function worker()
 yield()
 error("after yield",0)
 reached=true
end
function _draw()
 local phase=n%3
 local color=0
 if phase==0 then
  reached=false
  co=cocreate(worker)
  if costatus(co)=="suspended" then color=2 end
 elseif phase==1 then
  local ok,v=coresume(co)
  if ok and v==nil and costatus(co)=="suspended" then color=3 end
 else
  local ok,msg=coresume(co)
  if ok==false and msg=="after yield" and costatus(co)=="dead" and not reached then color=4 end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        error_cart = cart.read_text()
        error_resume = capture(reference, "error_resume")
        # flip presents the middle frame while the caller is still in coresume.
        cart.write_text(header + """n=0
function worker(x)
 cls(3)
 flip()
 if costatus(co)=="running" then return x+1 end
end
function _draw()
 local color=0
 if n%2==0 then
  co=cocreate(worker)
  if costatus(co)=="suspended" then color=2 end
 else
  local ok,v=coresume(co,n)
  if ok and v==n+1 and costatus(co)=="dead" then color=4 end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        flip_cart = cart.read_text()
        flip_resume = capture(reference, "flip_resume")
        # The caller and suspended worker must share the same captured local.
        cart.write_text(header + """n=0
function worker(seed)
 local x=seed
 bump=function()
  x+=7
  return x
 end
 yield()
 x+=1
 return x
end
function _draw()
 local phase=n%3
 local color=0
 if phase==0 then
  co=cocreate(worker)
  local ok=coresume(co,n)
  if ok and costatus(co)=="suspended" then color=2 end
 elseif phase==1 then
  if bump()==n+6 and costatus(co)=="suspended" then color=3 end
 else
  local ok,v=coresume(co)
  if ok and v==n+6 and costatus(co)=="dead" and bump()==v+7 then color=4 end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        upvalue_cart = cart.read_text()
        open_upvalue = capture(reference, "open_upvalue")
        # Check identity across frames, including the table returned by setmetatable.
        cart.write_text(header + """n=0
function _draw()
 local phase=n%3
 local color=0
 if phase==0 then
  t={x=n}
  keeper=setmetatable({},{stamp=n})
  first={}
  second={}
  if getmetatable(t)==nil and setmetatable(t,first)==t and getmetatable(t)==first then color=2 end
 elseif phase==1 then
  local pressure={}
  local m=getmetatable(keeper)
  if m and m.stamp==n-1 and getmetatable(t)==first and setmetatable(t,second)==t and getmetatable(t)==second then color=3 end
 else
  if getmetatable(t)==second and setmetatable(t,nil)==t and getmetatable(t)==nil and t.x==n-2 then color=4 end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        metatable_cart = cart.read_text()
        metatable = capture(reference, "metatable")
        # A local false still shadows the fallback. Removing it exposes a live lookup.
        cart.write_text(header + """n=0
function _draw()
 local phase=n%3
 local color=0
 if phase==0 then
  fallback={x=n,[1]=n}
  t=setmetatable({x=false},{__index=fallback})
  if t.x==false then color=2 end
 elseif phase==1 then
  t.x=nil
  if t.x==n-1 and t[1]==n-1 then color=3 end
 else
  fallback.x=n
  if t.x==n and t.missing==nil then color=4 end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        table_index_cart = cart.read_text()
        table_index = capture(reference, "table_index")
        # Close the chain only after both successful lookups in the same coroutine.
        cart.write_text(header + """n=0
function worker()
 local last={x=n}
 local middle=setmetatable({x=false},{__index=last})
 local first=setmetatable({},{__index=middle})
 observed=first.x
 yield()
 middle.x=nil
 observed=first.x
 yield()
 setmetatable(last,{__index=middle})
 return first.missing
end
function _draw()
 local phase=n%3
 local color=0
 if phase==0 then co=cocreate(worker) end
 local ok,v=coresume(co)
 if phase==0 then
  if ok and observed==false and costatus(co)=="suspended" then color=2 end
 elseif phase==1 then
  if ok and observed==n-1 and costatus(co)=="suspended" then color=3 end
 else
  if ok==false and costatus(co)=="dead" and type(v)=="string" and sub(v,#v-15)=="loop in gettable" then color=4 end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        index_chain_cart = cart.read_text()
        index_chain = capture(reference, "index_chain")
        # A lookup returns one value even when the fallback returns two.
        cart.write_text(header + """n=0
function lookup(receiver,key)
 calls+=1
 if receiver==t and key=="x" then return n,99 end
 if receiver==t and key==7 then return false,99 end
end
function _draw()
 local phase=n%3
 local color=0
 if phase==0 then
  calls=0
  t=setmetatable({x=false},{__index=lookup})
  if t.x==false and calls==0 then color=2 end
 elseif phase==1 then
  t.x=nil
  local value,extra=t.x
  if value==n and extra==nil and calls==1 then color=3 end
 else
  local value,extra=t[7]
  if value==false and extra==nil and calls==2 then color=4 end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        function_index_cart = cart.read_text()
        function_index = capture(reference, "function_index")
        # __newindex only sees absent keys: existing keys, table and function fallbacks.
        cart.write_text(header + """n=0
calls=0
function store(receiver,key,value)
 calls+=1
 if receiver==t then
  if key=="x" and value==n then seen+=1 end
  if key==7 and value==false then seen+=1 end
  if key==8 and value==nil then seen+=1 end
 end
 return 99
end
function _draw()
 local phase=n%3
 local color=0
 if phase==0 then
  fallback={}
  t=setmetatable({1,2,3,x=false},{__newindex=fallback})
  t.x=n
  t[2]=n
  t.y=n
  t[4]=n
  t[7]=n
  if t.x==n and t[2]==n and t.y==nil and t[4]==nil and t[7]==nil and #t==3
   and fallback.x==nil and fallback[2]==nil and fallback.y==n and fallback[4]==n and fallback[7]==n then color=2 end
 elseif phase==1 then
  t.x=nil
  fallback.x=nil
  t.x=n
  if t.x==n-1 or t.x==nil then
   if fallback.x==n then color=3 end
  end
 else
  calls=0 seen=0
  t=setmetatable({x=false},{__newindex=store})
  t.x=1
  t.x=nil
  if calls==0 then
   t.x=n
   t[7]=false
   t[8]=nil
   if calls==3 and seen==3 and t.x==nil and t[7]==nil then color=4 end
  end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        newindex_cart = cart.read_text()
        newindex = capture(reference, "newindex")
        # An existing key stops the chain; closing it fails only for absent keys.
        cart.write_text(header + """n=0
function worker()
 local last={}
 local middle=setmetatable({b=false},{__newindex=last})
 local first=setmetatable({},{__newindex=middle})
 first.a=n
 observed=last.a
 yield()
 first.b=n
 if last.b==nil and middle.a==nil then observed=middle.b end
 yield()
 setmetatable(last,{__newindex=middle})
 first.b=n
 first.missing=1
 observed=nil
end
function _draw()
 local phase=n%3
 local color=0
 if phase==0 then co=cocreate(worker) end
 local ok,v=coresume(co)
 if phase==0 then
  if ok and observed==n and costatus(co)=="suspended" then color=2 end
 elseif phase==1 then
  if ok and observed==n and costatus(co)=="suspended" then color=3 end
 else
  if ok==false and costatus(co)=="dead" and type(v)=="string" and sub(v,#v-15)=="loop in settable" then color=4 end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        newindex_chain_cart = cart.read_text()
        newindex_chain = capture(reference, "newindex_chain")
        # A metamethod may suspend: the pending call keeps its registers and is
        # not looked up again, even if the metatable changes meanwhile.
        cart.write_text(header + """n=0
function lookup(...)
 local receiver,key=...
 local marker=key
 yield()
 if receiver==t and marker=="x" then return n,99 end
end
function store(receiver,key,value)
 local a,b=key,value
 yield()
 if receiver==t then stored=a slot=b end
end
function worker()
 local keep=n
 local first,extra=t.x
 observed=first
 if extra~=nil or keep~=n-1 then observed=nil end
 t.y=keep
 if keep~=n-2 then slot=nil end
end
function _draw()
 local phase=n%3
 local color=0
 if phase==0 then
  observed=nil stored=nil slot=nil
  mt={__index=lookup,__newindex=store}
  t=setmetatable({},mt)
  co=cocreate(worker)
  if coresume(co) and observed==nil and costatus(co)=="suspended" then color=2 end
 elseif phase==1 then
  mt.__index=nil
  if coresume(co) and observed==n and stored==nil and costatus(co)=="suspended" then color=3 end
 else
  mt.__newindex=nil
  if coresume(co) and stored=="y" and slot==n-2 and costatus(co)=="dead" then color=4 end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        meta_yield_cart = cart.read_text()
        meta_yield = capture(reference, "meta_yield")
        # error() inside a metamethod ends the coroutine, then a new one runs.
        cart.write_text(header + """n=0
function read() error("read",0) end
function write() error("write",0) end
function reader()
 local x=t.x
 reached=true
end
function writer()
 t.y=1
 reached=true
end
function plain(r,k) return k end
function worker()
 local a=u.abc
 yield()
 observed=a
end
function _draw()
 local phase=n%3
 local color=0
 if phase==0 then
  reached=false observed=nil
  t=setmetatable({},{__index=read,__newindex=write})
  local co=cocreate(reader)
  local ok,v=coresume(co)
  if ok==false and v=="read" and costatus(co)=="dead" and not reached then color=2 end
 elseif phase==1 then
  local co=cocreate(writer)
  local ok,v=coresume(co)
  if ok==false and v=="write" and costatus(co)=="dead" and not reached then color=3 end
 else
  u=setmetatable({},{__index=plain})
  local co=cocreate(worker)
  if coresume(co) and coresume(co) and observed=="abc" and costatus(co)=="dead" then color=4 end
 end
 cls(color)
 n+=1
end
__gfx__
""")
        meta_error_cart = cart.read_text()
        meta_error = capture(reference, "meta_error")
        # flip() inside metamethods, on the main thread and inside a coroutine.
        cart.write_text(header + """n=0
function lookup(receiver,key)
 local a=key
 cls(2)
 flip()
 if a=="x" then return 3 end
end
function store(receiver,key,value)
 local b=value
 cls(4)
 flip()
 stored=b
end
function worker()
 while true do
  local v=t.x
  cls(v)
  flip()
  stored=nil
  t.y=v+n
  if stored~=v+n then stop_here() end
  n+=1
 end
end
t=setmetatable({},{__index=lookup,__newindex=store})
co=cocreate(worker)
while true do
 coresume(co)
end
__gfx__
""")
        meta_flip_cart = cart.read_text()
        meta_flip = capture(reference, "meta_flip")
        # Operator metamethods and raw access: one pixel per check, against femto8.
        cart.write_text(header + """n=0
m={}
function v(x) return setmetatable({x=x},m) end
m.__add=function(a,b) return 1 end
m.__sub=function(a,b) return 2 end
m.__mul=function(a,b) return 3 end
m.__div=function(a,b) return 4 end
m.__mod=function(a,b) return 5 end
m.__pow=function(a,b) return 6 end
m.__unm=function(a) return 7 end
m.__eq=function(a,b) return a.x==b.x end
m.__lt=function(a,b) return a.x<b.x end
m.__len=function(a) return a.x end
m.__concat=function(a,b) return "c" end
m.__call=function(self,p,q) return self.x+p+q end
function _draw()
 cls()
 local a,b=v(n%5),v(2)
 local r={a+1,1-a,a*b,a/2,a%2,a^2,-a,#a,a(n%3,1)}
 for i=1,#r do pset(i,n%128,r[i]%16) end
 local t={a==b,a~=b,a<b,a<=b,a>b,a>=b,rawequal(a,b),(a..2)=="c",("x"..a)=="c",rawlen({1,2,3})==3}
 for i=1,#t do pset(20+i,n%128,t[i] and 11 or 8) end
 local u=setmetatable({},{__index=function() return 9 end,__newindex=function() end})
 rawset(u,"k",n%7)
 u.z=1
 pset(40,n%128,u.k)
 pset(41,n%128,rawget(u,"z")==nil and 12 or 8)
 pset(42,n%128,u.q)
 n+=1
end
__gfx__
""")
        operators_cart = cart.read_text()
        operators = capture(reference, "operators")
        # cartdata, dget, dset: 64 fixed-point slots, against femto8.
        cart.write_text(header + """n=0
first=cartdata("p8desync")
again=cartdata("p8desync")
function _draw()
 cls()
 local i=n%64
 dset(i,n*0.25-3)
 dset((i+1)%64,-32768)
 pset(1,n%128,again and 8 or 11)
 pset(2,n%128,dget(i)==n*0.25-3 and 11 or 8)
 pset(3,n%128,dget((i+1)%64)==-32768 and 11 or 8)
 pset(4,n%128,flr(dget(i))%16)
 n+=1
end
__gfx__
""")
        cartdata_cart = cart.read_text()
        cartdata = capture(reference, "cartdata")
        # mset, sset, fset: the cartridge data written, read back and drawn, against femto8.
        cart.write_text(header + """n=0
function _draw()
 cls(1)
 local i=n%64
 for x=0,7 do sset(8+x,(i+x)%8,(n+x)%16) end
 mset(i%16,2,1)
 fset(1,n%256)
 fset(2,3,n%2==0)
 map(0,0,0,0,16,4,0)
 spr(1,40,40)
 pset(0,100,mget(i%16,2))
 pset(1,100,sget(8,i%8))
 pset(2,100,fget(1)%16)
 pset(3,100,fget(2,3) and 11 or 8)
 n+=1
end
__gfx__
""")
        writes_cart = cart.read_text()
        writes = capture(reference, "writes")
        # fillp on the shapes, two colours and transparency, against femto8.
        cart.write_text(header + """n=0
function _draw()
 cls(1)
 fillp()
 rectfill(0,0,127,127,2)
 fillp(n*37%32768)
 rectfill(3,5,60,40,0x8b)
 circfill(90,30,20,0x3a)
 line(0,50,127,90,0x7c)
 rect(10,60,50,100,0x4d)
 fillp(0x5a5a+0x0.8)
 ovalfill(60,60,120,110,0x9e)
 pset(5,120,0x21)
 pset(6,120,0x21)
 camera(3,2)
 rectfill(20,100,70,126,0x6f)
 camera()
 n+=1
end
__gfx__
""")
        fill_cart = cart.read_text()
        fill = capture(reference, "fill")
        # peek, poke, memcpy, memset, reload and @ % $ over the memory map, against femto8.
        cart.write_text(header + """n=0
function _draw()
 cls(1)
 reload(0,0,64)
 poke(0x4300,n%256,7,9)
 poke2(0x4310,-n)
 poke4(0x4320,n*0.5)
 memset(0x6000,0x21,128)
 memcpy(0x6100,0x6000,64)
 poke(0x6200,@0x4300,peek(0x4301),@0x4302)
 local a,b=peek(0x4301,2)
 pset(0,40,a)
 pset(1,40,b)
 pset(2,40,(%0x4310==-n) and 11 or 8)
 pset(3,40,($0x4320==n*0.5) and 11 or 8)
 pset(4,40,(peek2(0x4310)==-n) and 11 or 8)
 pset(5,40,(peek4(0x4320)==n*0.5) and 11 or 8)
 poke(0x0001,n%256)
 pset(6,40,peek(0x0001)%16)
 reload(0x4400,0,4)
 pset(7,40,peek(0x4401)%16)
 poke(0x5f00,3)
 rectfill(0,50,20,60,0)
 poke(0x5f00,0x10)
 poke(0x5f28,n%8)
 rectfill(0,70,20,80,12)
 poke2(0x5f28,0)
 pset(8,40,peek(0x5f25)%16)
 n+=1
end
__gfx__
""")
        mem_cart = cart.read_text()
        mem = capture(reference, "mem")
        # split: separator, chunk size, conversion, empty fields, under collection, against femto8.
        cart.write_text(header + """n=0
function _draw()
 cls(1)
 local a=split("12,-3.5,ab,,0x10,"..n)
 local b=split("abcdefg",3)
 local c=split("1 2 3"," ",false)
 local d=split("xyz","")
 local e=split(n*10+5,"x")
 pset(0,20,#a)
 pset(1,20,a[1]+a[2])
 pset(2,20,a[3]=="ab" and 11 or 8)
 pset(3,20,a[4]=="" and 11 or 8)
 pset(4,20,a[5]%16)
 pset(5,20,a[6]%16)
 pset(6,20,#b)
 pset(7,20,b[3]=="g" and 11 or 8)
 pset(8,20,c[2]=="2" and 11 or 8)
 pset(9,20,#d)
 pset(10,20,d[2]=="y" and 11 or 8)
 pset(11,20,#e)
 pset(12,20,#split(""))
 pset(13,20,split("a;b",";")[2]=="b" and 11 or 8)
 n+=1
end
__gfx__
""")
        split_cart = cart.read_text()
        split_trace = capture(reference, "split")
        # filled ellipses under clip and camera, and sqrt over its range, against femto8.
        cart.write_text(header + """n=0
function _draw()
 cls(1)
 clip(3,5,100+n%20,90)
 camera(n%7-3,n%5-2)
 circfill(n%140-10,40,n%23,8)
 ovalfill(-20+n%9,60,50+n%11,100,11)
 circfill(101,7,12,12)
 camera()
 clip()
 local v={0,0.0001,1,2,n,n*0.37,32767,16384.5,-4}
 for i=1,#v do
  local r=sqrt(v[i])
  pset(i,110,flr(r)%16)
  pset(i,111,flr(r*16)%16)
  pset(i,112,flr(r*256)%16)
  pset(i,113,flr(r*4096)%16)
 end
 n+=1
end
__gfx__
""")
        spans_cart = cart.read_text()
        spans = capture(reference, "spans")
        # _ENV as a value and as a local, computed global names, objects as environments.
        cart.write_text(header + """n=0
g=_ENV
function step(_ENV)
 x+=vx
 if x>100 or x<0 then vx=-vx end
end
a=setmetatable({x=3,vx=2},{__index=_ENV})
function show(_ENV)
 pset(x,30,8)
end
function _update()
 step(a)
 g["v"..(n%4)]=n
 _ENV.n=n+1
end
function _draw()
 cls(1)
 show(a)
 local total=0
 for i=0,3 do total+=g["v"..i] or 0 end
 pset(total%128,40,11)
 do
  local outer=_ENV
  local _ENV={w=5,pset=outer.pset}
  w+=1
  pset(w,50,12)
 end
 pset(n%128,60,g.n==n and 10 or 8)
end
__gfx__
""")
        env_cart = cart.read_text()
        env_trace = capture(reference, "env")
        # stat: the figures that do not depend on the machine, against femto8.
        cart.write_text(header + """n=0
function _draw()
 cls(1)
 pset(stat(7),20,8)
 pset(stat(8),21,9)
 pset(stat(3),22,10)
 pset(#stat(4)+#stat(6),23,11)
 pset(stat(0)>0 and 1 or 2,24,12)
 n+=1
end
__gfx__
""")
        stat_cart = cart.read_text()
        stat_trace = capture(reference, "stat")
        # Sound progression against femto8: which sfx and pattern each channel is at
        # (the synths are independent, so samples are not comparable).
        sfx = "".join("00%02x0000" % speed + "18070" * 32 + "\n" for speed in (16, 16))  # femto8 uses speed+1: equal only here
        cart.write_text(header + """n=0
function _draw()
 cls(1)
 if n==10 then music(0) end
 if n==200 then sfx(1,3) end
 if n==340 then music(-1) end
 if n!=10 and n!=200 and n!=340 then -- femto8 applies a command at the next audio render
  for i=0,3 do pset(stat(46+i)+40,i*2,7) end -- femto8's stat(50..53) is in samples
  pset(stat(54)+40,20,8)
  pset(stat(57) and 1 or 2,22,9)
 end
 n+=1
end
__gfx__
__sfx__
""" + sfx + "__music__\n00 00424344\n01 00424344\n02 01424344\n")
        audio_cart = cart.read_text()
        audio_trace = capture(reference, "audiostat")
        # sspr under clip, camera, flips and scales; a fill pattern leaves sprites and text alone.
        cart.write_text(header + """n=0
for y=0,15 do for x=0,15 do sset(x,y,(x+y*3)%16) end end
function _draw()
 cls(1)
 fillp(0x5a5a)
 clip(5,7,90+n%30,80)
 camera(n%11-5,n%9-4)
 sspr(0,0,16,16,n%40-20,n%33-10,20+n%70,5+n%90,n%2==0,n%3==0)
 sspr(3,2,-9,7,60,40,33,21)
 spr(0,100,60,2,2)
 map(0,0,0,100,8,2)
 print("fill "..n,30,30,0x7a)
 camera()
 clip()
 sspr(0,0,16,16,-200,4,500,30)
 rectfill(0,120,40,127,0x2c)
 fillp()
 n+=1
end
__gfx__
""")
        sspr_cart = cart.read_text()
        sspr_trace = capture(reference, "sspr")
        # spr at every alignment, over the clip edges, flipped, with and without palette changes.
        cart.write_text(header + """n=0
for y=0,15 do for x=0,15 do sset(x,y,(x*5+y)%7>1 and (x+y*3)%16 or 0) end end
function _draw()
 cls(5)
 if n%4>=2 then pal(3,9) palt(0,false) palt(7,true) end
 clip(3+n%9,2,100+n%13,110)
 camera(n%5-2,n%3-1)
 for i=0,15 do spr(i%2,i*9-6+n%8,i*7-5,1,1,i%3==0,i%5==0) end
 spr(0,n%140-10,60,2,2,n%2==0,false)
 map(0,0,-3,100,4,2)
 pal()
 palt()
 camera()
 clip()
 spr(1,-5,-5) spr(1,123,123) spr(1,121,0)
 n+=1
end
__gfx__
""")
        spr_cart = cart.read_text()
        spr_trace = capture(reference, "spr")
        cart.write_text(original)
        native = build(folder, project, None, args.lib)
        base = capture(native, "base")

        def compare(other, domain=None, frame=None, offset=None, baseline=base):
            cmd = [args.deepeel, "desync", baseline, other, "--window", "1"]
            if domain:
                cmd.extend(["--domain", domain])
            result = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                    env=env, text=True)
            expected = ["identical over 600 frame(s)"] if frame is None else [
                f"A frame {frame}, B frame {frame}", f"block {domain}", f"first at +{offset}"]
            if result.returncode != int(frame is not None) or any(
                    part not in result.stdout for part in expected):
                raise AssertionError(result.stdout)
            if domain and "only in" in result.stdout:
                raise AssertionError(result.stdout)

        compare(explicit, baseline=callbacks)
        compare(coroutine_cycle, "screen", baseline=expected_cycle)
        compare(dead_resume, "screen", baseline=expected_cycle)
        compare(nested_resume, "screen", baseline=expected_cycle)
        compare(active_resume, "screen", baseline=expected_cycle)
        compare(error_resume, "screen", baseline=expected_cycle)
        compare(flip_resume, "screen", baseline=expected_cycle)
        compare(open_upvalue, "screen", baseline=expected_cycle)
        compare(metatable, "screen", baseline=expected_cycle)
        compare(table_index, "screen", baseline=expected_cycle)
        compare(index_chain, "screen", baseline=expected_cycle)
        compare(function_index, "screen", baseline=expected_cycle)
        compare(newindex, "screen", baseline=expected_cycle)
        compare(newindex_chain, "screen", baseline=expected_cycle)
        compare(meta_yield, "screen", baseline=expected_cycle)
        compare(meta_error, "screen", baseline=expected_cycle)
        compare(meta_flip, "screen", baseline=expected_cycle)
        print("PICO-8 DSY4: femto8 yield, error and flip inside metamethods OK")
        print("PICO-8 DSY4: femto8 __newindex existing keys, table, function, chain and cycle OK")
        print("PICO-8 DSY4: femto8 function __index arguments, results and call count OK")
        print("PICO-8 DSY4: femto8 chained __index and cycle error OK")
        print("PICO-8 DSY4: femto8 table __index shadowing, deletion and mutation OK")
        print("PICO-8 DSY4: femto8 metatable identity, replacement and removal OK")
        print("PICO-8 DSY4: femto8 shared upvalue across yield and return OK")
        print("PICO-8 DSY4: femto8 flip inside coresume OK")
        print("PICO-8 DSY4: femto8 coroutine error after yield OK")
        print("PICO-8 DSY4: femto8 self and parent resume rejection OK")
        print("PICO-8 DSY4: femto8 nested coroutine states and results OK")
        for domain in ("input", "screen", "palette", "rng", "fps"):
            compare(oracle, domain)
        compare(capture(native, "repeat"))
        compare(capture(native, "restored", restore=301))
        changed = capture(native, "changed", script + ",100:16:1", 99)
        compare(changed, "input", 101, "0000")
        compare(changed, "screen", 102, "0299")
        alias = capture(native, "alias", script + ",100:32:1")
        compare(alias, "screen")
        compare(alias, "logic", 102, "")
        effects = capture(native, "effects", script + ",100:7:1")
        compare(effects, "palette", 102, "0011")
        compare(effects, "rng", 102, "")
        compare(effects, "audio", 102, "")
        compare(effects, "screen")
        cart.write_text(header + """local n=0
local function present(x)
 local t={x=x}
 cls(btn(4) and 8 or 1)
 pset(n%128,0,7)
 flip()
 return t.x+1
end
local function step(x)
 return present(x)
end
while true do
 n=step(n)
end
__gfx__
""")
        loop = folder / "loop"
        subprocess.run([args.generator, cart, "--target", "desktop", "-o", loop], check=True)
        for stress in (False, True):
            exe = build(folder, loop, None, args.lib, gc_stress=stress)
            frames = capture(exe, f"loop-{stress}")
            for domain in ("input", "screen", "palette", "rng", "fps"):
                compare(frames, domain, baseline=explicit)
            compare(capture(exe, f"resume-{stress}", restore=301), baseline=frames)
        cart.write_text(callback_cart)
        project = folder / "phases"
        subprocess.run([args.generator, cart, "--target", "desktop", "-o", project], check=True)
        exe = build(folder, project, None, args.lib)
        frames = capture(exe, "native-phases")
        for domain in ("input", "screen", "palette", "rng", "fps"):
            compare(frames, domain, baseline=phases)
        compare(capture(exe, "resume-phases", restore=301), baseline=frames)
        for name, source, expected in (
            ("coroutine", coroutine_cart, coroutine_cycle),
            ("dead_resume", dead_cart, dead_resume),
            ("nested_resume", nested_cart, nested_resume),
            ("active_resume", active_cart, active_resume),
            ("error_resume", error_cart, error_resume),
            ("flip_resume", flip_cart, flip_resume),
            ("open_upvalue", upvalue_cart, open_upvalue),
            ("metatable", metatable_cart, metatable),
            ("table_index", table_index_cart, table_index),
            ("index_chain", index_chain_cart, index_chain),
            ("operators", operators_cart, operators),
            ("cartdata", cartdata_cart, cartdata),
            ("writes", writes_cart, writes),
            ("fill", fill_cart, fill),
            ("mem", mem_cart, mem),
            ("split", split_cart, split_trace),
            ("spans", spans_cart, spans),
            ("env", env_cart, env_trace),
            ("stat", stat_cart, stat_trace),
            ("audiostat", audio_cart, audio_trace),
            ("sspr", sspr_cart, sspr_trace),
            ("spr", spr_cart, spr_trace),
            ("meta_yield", meta_yield_cart, meta_yield),
            ("meta_error", meta_error_cart, meta_error),
            ("meta_flip", meta_flip_cart, meta_flip),
            ("function_index", function_index_cart, function_index),
            ("newindex", newindex_cart, newindex),
            ("newindex_chain", newindex_chain_cart, newindex_chain),
        ):
            cart.write_text(source)
            project = folder / name
            subprocess.run([args.generator, cart, "--target", "desktop", "-o", project], check=True)
            for stress in (False, True):
                exe = build(folder, project, None, args.lib, gc_stress=stress)
                frames = capture(exe, f"{name}-{stress}")
                for domain in ("input", "screen", "palette", "rng", "fps"):
                    compare(frames, domain, baseline=expected)
                # Frame 302 ends at the internal flip for flip_resume.
                compare(capture(exe, f"{name}-restore-{stress}", restore=302), baseline=frames)
        print("PICO-8 DSY4: coroutines, shared upvalue, metatables, GC stress and restore OK")
        print("PICO-8 DSY4: nested flip, GC stress and resume OK")
        print("PICO-8 DSY4: femto8, replay, restore, input, screen, aliases, palette, RNG and audio OK")


if __name__ == "__main__":
    main()
