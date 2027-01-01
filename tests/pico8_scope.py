"""Check PICO-8 scope resolution: flags of the variables, then (--witness)
the upvalues and locals of every function against the historical compiler."""
import argparse
import os
from pathlib import Path
import random
import subprocess
import tempfile

from pico8_lex import CONVERTER, compile_c, corpus, run
from pico8_baseline import ROOT, WORK
from pico8_random import Program

# source and the report: one line per function, flags c(aptured) a(ssigned) l(oop)
CASES = [
    ("local a a=1 x=a", "up _ENV:1 local a[a]\n"),
    ("local a,b function f() b=a end",
     "up _ENV:1 local a[c] b[ca]\nup b:1 a:1 local\n"),
    ("local a function f() return function() a+=1 end end",
     "up _ENV:1 local a[ca]\nup a:1 local\nup a:0 local\n"),
    ("for i=1,3 do local x=i add(t,function() return x,i end) end",
     "up _ENV:1 local i[cl] x[cl]\nup x:1 i:1 local\n"),
    ("while u do local a end local b repeat local c until c",
     "up _ENV:1 local a[l] b[] c[l]\n"),
    ("local x=x local function g() return g end",
     "up _ENV:1 local x[] g[c]\nup g:1 local\n"),
    ("function t:m(a) return self,a end", "up _ENV:1 local\nup local self[] a[]\n"),
    ("local _ENV={} function f() y=1 end", "up _ENV:1 local _ENV[c]\nup _ENV:1 local\n"),
]


def report(exe, sources, *args):
    rows = run(exe, sources, *args).split(b"\0")[:-1]
    assert len(rows) == len(sources), (len(rows), len(sources))
    return rows


def constructs(exe):
    for (source, expected), row in zip(CASES, report(exe, [c.encode() for c, _ in CASES], "flags")):
        assert row.decode() == expected, (source, row.decode())
    print(len(CASES), "binding cases verified")


def scoped_program(rng, depth=0, loop=False, vararg=True):
    """Statements over a few names, so that shadowing and captures are common."""
    names = ["a", "b", "c", "d", "_ENV", "print"]
    def name():
        return rng.choice(names[:4] if rng.random() < 0.9 else names)
    def value():
        kind = rng.randrange(6 if depth < 4 else 3)
        if kind < 2:
            return name()
        if kind == 2:
            return f"{name()}.{name()}"
        if kind == 3:
            return f"{{{value()},[{name()}]={value()}}}"
        return (f"function({rng.choice(['', name(), name() + ',' + name()])}) "
                f"{scoped_program(rng, depth + 1, False, False)} end")
    out = []
    for _ in range(rng.randrange(1, 5)):
        body = lambda inside: scoped_program(rng, depth + 1, inside, vararg)
        choice = rng.randrange(14 if depth < 4 else 5)
        if choice == 0:
            out.append(f"local {name()},{name()}={value()}")
        elif choice == 1:
            out.append(f"{name()},{name()}.x={value()},{value()}")
        elif choice == 2:
            out.append(f"{name()}+={value()}")
        elif choice == 3:
            out.append(f"{name()}({value()})")
        elif choice == 4:
            out.append(f"{name()}.{name()}:{name()}({value()})")
        elif choice == 5:
            out.append(f"local function {name()}() {scoped_program(rng, depth + 1, False, False)} end")
        elif choice == 6:
            out.append(f"function {name()}.x:y({name()}) {scoped_program(rng, depth + 1, False, False)} end")
        elif choice == 7:
            out.append(f"for {name()}={value()},{value()} do {body(True)} end")
        elif choice == 8:
            out.append(f"for {name()},{name()} in {value()} do {body(True)} end")
        elif choice == 9:
            out.append(f"repeat {body(True)} until {name()}")
        elif choice == 10:
            out.append(f"while {value()} do {body(True)} end")
        elif choice == 11:
            out.append(f"if {name()} then {body(loop)} else {body(loop)} end")
        elif choice == 12:
            out.append(f"do {body(loop)} end")
        elif depth == 0:
            # nested "?" are line-bound differently by the witness (F3)
            out.append(f"?{name()},{value()}\n")
        else:
            out.append(f"print({value()})")
    return " ".join(out)


def reference(witness, chunks):
    """The witness corrupts its own memory over long batches containing "?":
    feed it a few sources per process, fewer after a crash."""
    try:
        return report(witness, chunks, "scope")
    except subprocess.CalledProcessError:
        if len(chunks) == 1:
            print("witness crash on", len(chunks[0]), "bytes")
            return [b"error\n"]
        half = len(chunks) // 2
        return reference(witness, chunks[:half]) + reference(witness, chunks[half:])


def differential(exe, witness, sources, seeds, count):
    sources = dict(sources)
    for seed in range(1, seeds + 1):
        sources[f"seed{seed}"] = Program(seed).cart().encode()
    rng = random.Random(1)
    for i in range(count):
        sources[f"scope{i}"] = scoped_program(rng).encode()
    names = list(sources)
    chunks = [sources[n] for n in names]
    mine = report(exe, chunks)
    theirs = [row for at in range(0, len(chunks), 100)
              for row in reference(witness, chunks[at:at + 100])]
    functions = 0
    for name, a, b in zip(names, mine, theirs):
        if b == b"error\n":
            continue
        assert a == b, (name, sources[name][:300], a[:400], b[:400])
        functions += a.count(b"\n")
    skipped = theirs.count(b"error\n")
    assert skipped < len(names) // 20, skipped
    print(len(names) - skipped, "sources,", functions, "functions with identical upvalues and locals")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--witness", action="store_true",
                        help="needs the historical front end built in PICO8_WORK and ../femto8")
    parser.add_argument("--seeds", type=int, default=200)
    parser.add_argument("--count", type=int, default=20000)
    args = parser.parse_args()
    WORK.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix="scope.", dir=WORK))
    print(out, flush=True)
    os.environ.update(ASAN_OPTIONS="detect_leaks=1:exitcode=77", UBSAN_OPTIONS="exitcode=78")
    exe = compile_c(out, "scope", [CONVERTER / "p8_lex.c", CONVERTER / "p8_parse.c",
                                   CONVERTER / "p8_scope.c", Path(__file__).with_suffix(".c")],
                    "-Wall", "-Wextra", "-Werror", "-I", CONVERTER,
                    "-fsanitize=address,undefined", "-fno-sanitize-recover=all")
    constructs(exe)
    if args.witness:
        src = ROOT.parent / "femto8/src"
        witness = compile_c(out, "witness", [Path(__file__).with_name("pico8_lex_witness.c")],
                            "-DLUA_USE_POSIX", f"-I{src}", f"-I{src / 'lua'}", f"-I{src / 'data'}",
                            WORK / "build/lib/libm0boy_p8_femto8.a", "-lm")
        os.environ["ASAN_OPTIONS"] = "detect_leaks=0:exitcode=77"
        differential(exe, witness, corpus(out, WORK / "build/bin/p8c"), args.seeds, args.count)


if __name__ == "__main__":
    main()
