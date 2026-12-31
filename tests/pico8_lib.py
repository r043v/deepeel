#!/usr/bin/env python3
"""ipairs, pack, holdframe, extcmd, stop, count, the inline natives, the C collision tests and the methods and record shapes kept in ROM on the native runtime, against femto8 for what femto8 has."""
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
function make(n)
 local o={}
 o.n=n
 o.get=function() return o.n end
 o.add=function(d) o.n+=d return o.get() end
 return o
end
local p,q=make(1),make(100)
local f=p.add
f(2) q.add(1)
printh(p.get().." "..q.get().." "..type(q.get).." "..tostr(p.get==p.get).." "..tostr(p.get==q.get))
local c,k=0,{}
for i=1,200 do k[i]=make(i) local t={{i},{i}} end
for key,v in pairs(p) do c+=1 if type(v)=="function" then v(0) end end
local x={z=1} x[f]=2
printh(c.." "..k[1].get()..k[200].add(1).." "..x[p.add])
local name="get" p[name]=function() return "over" end
c=0 for key,v in pairs(p) do c+=1 end
printh(p.get().." "..c)
local r={a=1,b=2,c=3}
local key="b"
r[key]=20 r.c=nil r[key.."x"]=5 rawset(r,"a",10)
c=0 local sum=0
for k,v in pairs(r) do c+=1 sum+=v end
printh(r.a.." "..r[key].." "..tostr(r.c).." "..rawget(r,"bx").." "..c.." "..sum)
r.c=7 printh(r.c..next({d=1,e=nil}))
local log=""
local m=setmetatable({u=nil,w=1},{__index=function(t,k) return "idx-"..k end,__newindex=function(t,k,v) log=log..k rawset(t,k,v) end})
local first=m.u
m.u=4 m.w=2 m.z=3
printh(first.." "..m.u.." "..m.w.." "..m.z.." "..log)
local many={}
for i=1,300 do many[i]={x=i,y=-i,s={p=i}} end
many[7].extra=1
for i=1,300 do local t={q=i,r={i}} end
c=0 for i=1,300 do c+=many[i].x+many[i].y+many[i].s.p end
printh(c.." "..many[7].extra)
local a={5,6,5,7,5}
printh(count(a).." "..count(a,5).." "..tostr(count(3)))
printh(flr(2.5)..max(-1,abs(-3))..min(4,flr("7.5")))
local objs={}
local function new(k,x,on) objs[#objs+1]={kind=k,x=x,h={x=1,w=8},on=on} end
new("a",0,true) new("b",0,true) new("a",50,false) new("a",100,true) new("a","200",true)
objs[#objs+1]=setmetatable({kind="a",h={x=1,w=8},on=true},{__index=function(t,k) return 300 end})
function hit(kind,ox)
 local other
 for i=1,#objs do
  other=objs[i]
  if other~=nil and other.kind==kind and other.on and other.x+other.h.x+other.h.w>ox and other.x+other.h.x<ox+4 then return other end
 end
 return nil
end
local function s(o) return o and tostr(o.x) or "-" end
printh(s(hit("a",0))..","..s(hit("a",52))..","..s(hit("a",105))..","..s(hit("a",203))..","..s(hit("a",303))..","..s(hit("c",0)))
function _draw() stop("end") end
'''
WANT = ['1=10', '2=20', '3=30', '3 1 [nil] c', '0', 'acc[nil][nil]e', '3 101 function true false', '3 1201 2', 'over 3', '10 20 [nil] 5 3 35', '7d', 'idx-u 4 2 3 uz', '-20386 1', '5 3 [nil]', '234', '0,-,100,200,300,-']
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
    print('PICO-8 ipairs, pack, holdframe, extcmd, stop, ROM methods and shapes: as expected')
