#!/usr/bin/env python3
"""Random PICO-8 Lua programs, native build against femto8, screen by screen.

Every function prints what it computed, so a wrong value shows on screen and
`deepeel desync` reports the frame. A failing seed keeps its cartridge:
rerun it alone with --seed N --count 1 --keep DIR."""
import argparse
import os
from pathlib import Path
import random
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from pico8_baseline import CART, GEN  # noqa: E402
from pico8_capture import build  # noqa: E402

FUNCTIONS, FRAMES = 18, 30
VARS = ("a", "b", "c", "d")


class Program:
    def __init__(self, seed):
        self.r = random.Random(seed)

    def number(self):
        r = self.r
        return r.choice((str(r.randint(-9, 9)), str(r.randint(-300, 300)),
                         f"{r.randint(-99, 99)}.{r.randint(1, 9999)}",
                         f"0x{r.randrange(0x8000):x}.{r.randrange(0x10000):04x}", "32767", "0.0001"))

    def atom(self, names):
        r = self.r
        k = r.random()
        if k < 0.55:
            return r.choice(names)
        if k < 0.65:
            return f"t[{r.randint(1, 4)}]"
        if k < 0.70:
            return r.choice(("t.x", "t.y", "g", "#t", "#s"))
        return self.number()

    def expr(self, names, depth=0):
        r = self.r
        if depth > 2 or r.random() < 0.3:
            return self.atom(names)
        x, y = self.expr(names, depth + 1), self.expr(names, depth + 1)
        k = r.randrange(9)
        if k == 0:
            return f"({x}{r.choice(('+', '-', '*'))} {y})"  # the space: `--` is a comment
        if k == 1:
            return f"({x}{r.choice(('/', chr(92), '%'))}{y})"
        if k == 2:
            return f"({x}{r.choice(('&', '|', '^^'))}{y})"
        if k == 3:
            return f"({x}{r.choice(('<<', '>>', '>>>', '<<>', '>><'))}{r.randint(0, 20)})"
        if k == 4:
            # `~(...)` is refused by femto8's preprocessor (PICO-8 takes it): bnot() instead
            return f"{r.choice(('-', 'bnot'))}({x})"
        if k == 5:
            return f"{r.choice(('flr', 'ceil', 'abs', 'sgn', 'sqrt', 'sin', 'cos'))}({x})"
        if k == 6:
            return f"{r.choice(('min', 'max', 'atan2'))}({x},{y})"
        if k == 7:
            return f"mid({x},{y},{self.expr(names, depth + 1)})"
        return f"(({self.condition(names, depth + 1)}) and {x} or {y})"

    def condition(self, names, depth=0):
        r = self.r
        c = f"{self.expr(names, depth + 1)}{r.choice(('<', '<=', '>', '>=', '==', '!='))}{self.expr(names, depth + 1)}"
        k = r.random()
        if depth < 2 and k < 0.2:
            return f"{c} {r.choice(('and', 'or'))} {self.condition(names, depth + 1)}"
        return f"not ({c})" if k < 0.3 else c

    def statement(self, index, names, depth):
        r = self.r
        v = r.choice(VARS)
        pad = " " * depth
        if r.random() < 0.12:
            return self.retype(names, depth, v)
        k = r.randrange(14 if depth < 3 else 8)
        if k == 0:
            return f"{pad}{v}={self.expr(names)}"
        if k == 1:
            return f"{pad}{v}{r.choice(('+=', '-=', '*=', '/=', '%='))}{self.expr(names)}"
        if k == 2:
            return f"{pad}t[{r.randint(1, 4)}]={self.expr(names)}"
        if k == 3:
            return f"{pad}t.{r.choice('xy')}={self.expr(names)}"
        if k == 4:
            return f"{pad}g={self.expr(names)}"
        if k == 5:
            return f"{pad}{v},{r.choice(VARS)}={self.expr(names)},{self.expr(names)}"
        if k == 6 and index:
            callee = r.randrange(index)
            return f"{pad}{v},{r.choice(VARS)}=f{callee}({self.expr(names)},{self.expr(names)})"
        if k == 7:
            return f"{pad}s=s..{r.choice((v, '\"x\"'))} s=sub(s,-12)"
        if k in (6, 7, 8):
            body = self.block(index, names, depth + 1)
            other = self.block(index, names, depth + 1)
            return f"{pad}if {self.condition(names)} then\n{body}\n{pad}else\n{other}\n{pad}end"
        if k == 9:
            i = f"i{depth}"
            body = self.block(index, names + (i,), depth + 1)
            step = r.choice(("", ",2", ",0.5"))
            return f"{pad}for {i}=1,{r.randint(0, 4)}{step} do\n{body}\n{pad}end"
        if k == 10:
            n = f"w{depth}"
            body = self.block(index, names + (n,), depth + 1)
            return (f"{pad}local {n}=0\n{pad}while {n}<{r.randint(1, 3)} do\n{pad} {n}+=1\n{body}\n"
                    f"{pad} if ({self.condition(names)}) break\n{pad}end")
        if k == 11:
            return (f"{pad}do local up={self.expr(names)}\n{pad} local h=function(p) up+=p\n  return up end\n"
                    f"{pad} {v}=h({self.expr(names)})+h(1)\n{pad}end")
        if k == 12:
            return (f"{pad}add(t,{self.expr(names)}) for e in all(t) do {v}+=e\n{pad}end "
                    f"del(t,t[{r.randint(1, 4)}])")
        return f"{pad}{v}=select({r.randint(1, 2)},{self.expr(names)},{self.expr(names)},{self.expr(names)})"

    def retype(self, names, depth, v):
        """A variable that stops being a number: what a type analysis must not miss."""
        r, pad = self.r, " " * depth
        k = r.randrange(4)
        if k == 0:  # a numeric string on one path only
            return (f"{pad}if {self.condition(names)} then\n{pad} {v}=\"{r.randint(0, 9)}\"\n{pad}end\n"
                    f"{pad}{v}={v}+{self.number()}")
        if k == 1:  # __add and __mul answer what they like
            return (f"{pad}{v}=setmetatable({{}},{{__add=function() return \"{r.randint(0, 9)}\" end}})+1\n"
                    f"{pad}{v}={v}*{self.number()}")
        if k == 2:  # a closure changes a captured local behind the caller's back
            return (f"{pad}do local u={self.number()}\n{pad} local h=function() u=\"{r.randint(0, 9)}\" end\n"
                    f"{pad} h()\n{pad} {v}=u+{self.number()}\n{pad}end")
        return (f"{pad}do local u={self.number()}\n{pad} for i{depth}=1,3 do\n{pad}  {v}=u+i{depth}\n"
                f"{pad}  u=(i{depth}==1) and \"{r.randint(0, 9)}\" or u\n{pad} end\n{pad}end")

    def block(self, index, names, depth):
        return "\n".join(self.statement(index, names, depth) for _ in range(self.r.randint(1, 3)))

    def function(self, index):
        names = VARS + ("p", "q")
        body = "\n".join(self.statement(index, names, 1) for _ in range(self.r.randint(3, 8)))
        start = ",".join(self.number() for _ in VARS)
        return (f"function f{index}(p,q)\n local {','.join(VARS)}={start}\n local s=\"\"\n{body}\n"
                f" return a+b,c^^d,s\nend")

    def cart(self):
        lines = ["g=0", "t={1,2,3,4,x=5,y=6}"]
        lines += [self.function(i) for i in range(FUNCTIONS)]
        lines += ["n=0", "function _draw()", " cls()", " g=0", " t={1,2,3,4,x=5,y=6}"]
        for i in range(FUNCTIONS):
            lines += [f" local x,y,s=f{i}(n,{self.number()})",
                      f" print(tostr(x,true)..\" \"..tostr(y,true)..\" \"..s,0,{i * 7},7)"]
        lines += [" n+=1", "end"]
        return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--generator", type=Path, default=GEN)
    parser.add_argument("--deepeel", type=Path, default=ROOT / "build/deepeel")
    parser.add_argument("--lib", type=Path, default=ROOT / "build/desync/libdsy4.a")
    parser.add_argument("--femto", type=Path, default=ROOT.parent / "femto8")
    parser.add_argument("--seed", type=int, default=1, help="first seed")
    parser.add_argument("--count", type=int, default=5)
    parser.add_argument("--keep", type=Path, help="copy failing cartridges here")
    args = parser.parse_args()
    env = {k: v for k, v in os.environ.items() if not k.startswith("DEEPEEL_DSY_")}
    header = CART.split("function counter")[0]
    failed = []
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp)
        cart = folder / "random.p8"
        reference = None
        for seed in range(args.seed, args.seed + args.count):
            cart.write_text(header + Program(seed).cart() + "__gfx__\n")
            project = folder / f"p{seed}"
            subprocess.run([args.generator, cart, "--target", "desktop", "-o", project], check=True,
                           stdout=subprocess.DEVNULL)
            if reference is None:  # femto8 loads the cartridge when it runs: built once
                (folder / "femto").mkdir()
                reference = build(folder / "femto", project, args.femto, args.lib)
            work = folder / f"b{seed}"
            work.mkdir()
            native = build(work, project, None, args.lib)
            traces = []
            for name, exe in (("femto", reference), ("native", native)):
                trace = work / f"{name}.dsy"
                run = subprocess.run([exe, cart, trace, str(FRAMES), "", "0"], env=env, timeout=60, cwd=work,
                                     capture_output=True, text=True)
                if run.returncode:
                    print(f"seed {seed}: {name} stopped: {(run.stderr or run.stdout)[-300:]}")
                traces.append(trace)
            result = subprocess.run([args.deepeel, "desync", *traces, "--window", "1"], env=env,
                                    capture_output=True, text=True)
            same = result.returncode == 0 and f"identical over {FRAMES} frame(s)" in result.stdout
            print(f"seed {seed}: {'identical' if same else 'DIFFERENT'}", flush=True)
            if not same:
                failed.append(seed)
                print(result.stdout[-600:])
                if args.keep:
                    args.keep.mkdir(parents=True, exist_ok=True)
                    shutil.copy(cart, args.keep / f"seed{seed}.p8")
    if failed:
        sys.exit(f"different seeds: {failed}")


if __name__ == "__main__":
    main()
