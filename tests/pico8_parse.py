"""Check the PICO-8 parser: short forms against their long spelling, refusals,
then (--witness) agreement with the historical compiler. The driver prints each
tree back with long forms and every operation parenthesized, so equal bytecode
means the tree holds the structure the witness saw."""
import argparse
import os
from pathlib import Path
import random
import re
import subprocess
import tempfile

from pico8_lex import CONVERTER, compile_c, corpus, run
from pico8_baseline import ROOT, WORK
from pico8_random import Program

# source and another spelling of the same tree
SAME = [
    ("if (a) b=1 c=2\nd=1", "if a then b=1 c=2 end d=1"),
    ("if (a) b=1 else c=2\nd=1", "if a then b=1 else c=2 end d=1"),
    ("if (a) b=1 else\nc=1", "if a then b=1 else end c=1"),
    ("if (a) b=1 --[[x\n]] c=1", "if a then b=1 c=1 end"),
    ("if (a) b=[[x\ny]] c=1", "if a then b=[[x\ny]] c=1 end"),
    ("if (a) ;\nc=1", "if a then end c=1"),
    ("if (a) return\nb=1", "if a then return end b=1"),
    ("if (a) return b,c\nd=1", "if a then return b,c end d=1"),
    ("if (a) if (b) c=1 else d=1\ne=1", "if a then if b then c=1 else d=1 end end e=1"),
    ("function f() if (a) return 1\nend", "function f() if a then return 1 end end"),
    ("for i=1,2 do if (a) b=1 end", "for i=1,2 do if a then b=1 end end"),
    ("if x then if (a) b=1 else c=2 end", "if x then if a then b=1 else c=2 end end"),
    ("while x do if (a) break\n end", "while x do if a then break end end"),
    ("if (a)[1] c=1", "if a[1] then c=1 end"),
    ("if (a) then b=1 end", "if a then b=1 end"),
    ("if (a) and b then c=1 end", "if a and b then c=1 end"),
    ("if (a)\nthen c=1 end", "if a then c=1 end"),
    ("if a==1 do b=1 end", "if a==1 then b=1 end"),
    ("while (a) a-=1 b=2\nc=1", "while a do a-=1 b=2 end c=1"),
    ("while (a) do a-=1 end", "while a do a-=1 end"),
    ("?b,c", "print(b,c)"),
    ("if (a) ?b\nc=1", "if a then print(b) end c=1"),
    ("if (a) b=1 else ?c", "if a then b=1 else print(c) end"),
    ("x=1 ?b\ny=2", "x=1 print(b) y=2"),
    ("a=b\n(c)()", "a=b(c)()"),
    ("x=a|b&c^^d<<e..f+g*h^i", "x=a|((b&c)^^(d<<(e..(f+(g*(h^i))))))"),
    ("x=a..b<<c", "x=(a..b)<<c"),
    ("x=@a^2+%b*$c", "x=(@(a^2))+((%b)*($c))"),
    ("x=-a^-b^c", "x=-(a^(-(b^c)))"),
    ("x=not a==b or c and d<e", "x=((not a)==b) or (c and (d<e))"),
    ("x=a\\b%c//d", "x=(a\\b)%c"),
    ("function a.b:c(d) return self end", "function a . b : c ( d ) return self; end"),
    ("goto l local a ::l::", "goto l; local a; ::l::"),
]
# source and the line of the error
BAD = [
    ("if (a)", 1), ("if (a)\nb=1", 2), ("if (a) --c\nb=1", 2), ("if (a\n) b=1", 2),
    ("if\n(a) b=1", 2), ("if a b=1", 1), ("if not (a) b=1", 1),
    ("if (a)+(b) c=1", 1), ("if (a) and (b) c=1", 1), ("if (a) (b)()", 1), ("if (a) b=1 end", 1),
    ("x=1\nif (a) b=f(1,\n2)", 3), ("if (a) for i=1,2 do\nend", 2), ("if x then\nelseif (a) b=1 end", 2),
    ("if (a) b=1\nelse c=1 end", 2), ("while (a) b() end", 1), ("?a ;", 1), ("?a;b=1", 1),
    ("?a b=1", 1), ("?a end", 1), ("if a then ?b end", 1), ("?a,1+\n2", 2), ("?a?b", 1),
    ("x=?a", 1), ("x=1\n\ny=!a", 3), ("a+1", 1), ("a", 1), ("(a)=1", 1), ("f()=1", 1),
    ("f()+=1", 1), ("(a)+=1", 1), ("a,b+=1", 1), ("a+=1,b", 1), ("local a+=1", 1),
    ("return 1 x=1", 1), ("x=function()\n return ... end", 2), ("break", 1),
    ("while 1 do local function f() break end end", 1), ("goto l", 1), ("::l:: ::l::", 1),
    ("do goto l local a ::l:: x=1 end", 1), ("local x <const> =1", 1), ("for i=1 do end", 1),
    ("local function a.b() end", 1), ("x=(1", 1), ("x={", 1), ("if a then\n\nb=1", 3),
    ("x=" + "(" * 300 + "1" + ")" * 300, 1), ("do " * 300 + "end " * 300, 1),
    ("x=a" + "+a" * 3000, 1), ("x=a" + ".b" * 3000, 1),
]
# acceptance differs from the witness on purpose (JOURNAL.fr.md, F3)
STRICTER = {"f()+=1", "(a)+=1"}


def parse(exe, sources):
    rows = run(exe, [s.encode("latin1") for s in sources]).split(b"\0")[:-1]
    assert len(rows) == len(sources)
    return rows


def mutants(rng, count):
    """Valid sources with a few tokens or line ends moved."""
    seeds = [s for pair in SAME for s in pair if "[[" not in s and "--" not in s]
    extra = ["\n", "\n", "end", "else", "then", "do", "(", ")", "?", ";", "=", "+=", "x", "if (a)",
             "while (a)", "return", "break", "local", "::l::", "goto l", "..."]
    for _ in range(count):
        words = rng.choice(seeds).replace("\n", " \n ").replace("(", " ( ").replace(")", " ) ")
        words = [w for w in words.split(" ") if w]
        for _ in range(rng.randrange(1, 4)):
            at = rng.randrange(len(words) + 1)
            action = rng.randrange(3)
            if action == 0 and words:
                del words[min(at, len(words) - 1)]
            elif action == 1:
                words.insert(at, rng.choice(extra))
            else:
                words.insert(at, "\n" + rng.choice(seeds) + "\n")
        yield " ".join(words)


def constructs(exe):
    flat = parse(exe, [s for pair in SAME for s in pair])
    for (left, right), a, b in zip(SAME, flat[::2], flat[1::2]):
        assert not a.startswith(b"error "), (left, a)
        assert a == b, (left, a, b)
    failed = False
    for (source, line), row in zip(BAD, parse(exe, [s for s, _ in BAD])):
        if not row.startswith(b"error %d " % line):
            print("MISMATCH", repr(source[:60]), line, row[:80])
            failed = True
    assert not failed
    # hostile input must neither crash nor loop
    rng = random.Random(7)
    words = ("if while do then end else elseif for in local function return ( ) { } [ ] , ; . : "
             ".. ... = += ? a b 1 'x' + - * / not # @ :: goto break until repeat\n").split(" ")
    soup = [" ".join(rng.choice(words + ["\n"]) for _ in range(rng.randrange(1, 60)))
            for _ in range(20000)]
    soup += mutants(rng, 30000)
    parse(exe, soup)
    print(len(SAME), "equivalences,", len(BAD), "refusals,", len(soup), "token soups and mutants verified")
    return soup


def expression(rng, depth):
    if depth > 3 or rng.random() < 0.3:
        return rng.choice(["a", "b", "c", "f(d)", "t.x", "t[a]", "#t", "{}", "'s'"])
    if rng.random() < 0.25:
        return rng.choice(["- ", "not ", "~", "#", "@", "%", "$"]) + expression(rng, depth + 1)
    if rng.random() < 0.08:
        return "(" + expression(rng, depth + 1) + ")"
    op = rng.choice("or and == ~= != < <= > >= | ^^ & << >> >>> <<> >>< .. + - * / \\ % ^".split())
    return f"{expression(rng, depth + 1)} {op} {expression(rng, depth + 1)}"


def reference_shapes(witness, chunks, crashes):
    """The witness itself dies on some sources: isolate them."""
    try:
        return run(witness, chunks, "shape").split(b"\n")[:-1]
    except subprocess.CalledProcessError:
        if len(chunks) == 1:
            crashes.append(chunks[0])
            return [b"crash"]
        half = len(chunks) // 2
        return (reference_shapes(witness, chunks[:half], crashes) +
                reference_shapes(witness, chunks[half:], crashes))


def differential(exe, witness, soup, sources, seeds):
    rng = random.Random(1)
    sources = dict(sources)
    for seed in range(1, seeds + 1):
        sources[f"seed{seed}"] = Program(seed).cart().encode()
    for i in range(3000):
        sources[f"expression{i}"] = f"local a,b x={expression(rng, 0)}".encode()
    names = list(sources)
    rebuilt = run(exe, [sources[n] for n in names], "?").split(b"\0")[:-1]
    for name, text in zip(names, rebuilt):
        assert not text.startswith(b"error "), (name, text)
    original = run(witness, [sources[n] for n in names], "shape").split(b"\n")
    again = run(witness, rebuilt, "shape").split(b"\n")
    compiled = 0
    for name, a, b, text in zip(names, original, again, rebuilt):
        # the witness refuses more than 255 registers and such limits
        if a == b"error":
            continue
        assert a == b, (name, a, b, sources[name][:200], text[:200])
        compiled += 1
    assert compiled > len(names) * 9 // 10, (compiled, len(names))

    # what the parser accepts must compile, and the converse
    chunks = [s.encode("latin1") for s, _ in BAD if len(s) < 200] + \
             [s.encode("latin1") for pair in SAME for s in pair] + [s.encode() for s in soup]
    mine = run(exe, chunks).split(b"\0")[:-1]
    crashes = []
    theirs = []
    for at in range(0, len(chunks), 1000):
        theirs += reference_shapes(witness, chunks[at:at + 1000], crashes)
    accepted, looser, stricter = 0, [], []
    for chunk, a, b in zip(chunks, mine, theirs):
        if b == b"crash":
            continue
        ok, reference = not a.startswith(b"error "), b != b"error"
        accepted += ok and reference
        if ok != reference and chunk.decode("latin1") not in STRICTER:
            (looser if ok else stricter).append(chunk)
    print(len(names), "sources,", compiled, "identical bytecode;", len(chunks),
          "chunks,", accepted, "accepted by both,", len(looser), "only by the parser,",
          len(stricter), "only by the witness,", len(crashes), "crash the witness")
    for chunk in sorted(crashes, key=len)[:3]:
        print("witness crash:", repr(chunk))
    return looser, stricter


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--witness", action="store_true",
                        help="needs the historical front end built in PICO8_WORK and ../femto8")
    parser.add_argument("--seeds", type=int, default=200)
    parser.add_argument("--show", type=int, default=0, help="print acceptance differences")
    args = parser.parse_args()
    WORK.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix="parse.", dir=WORK))
    print(out, flush=True)
    os.environ.update(ASAN_OPTIONS="detect_leaks=1:exitcode=77", UBSAN_OPTIONS="exitcode=78")
    exe = compile_c(out, "parse", [CONVERTER / "p8_lex.c", CONVERTER / "p8_parse.c",
                                   Path(__file__).with_suffix(".c")],
                    "-Wall", "-Wextra", "-Werror", "-I", CONVERTER,
                    "-fsanitize=address,undefined", "-fno-sanitize-recover=all")
    soup = constructs(exe)
    if args.witness:
        src = ROOT.parent / "femto8/src"
        witness = compile_c(out, "witness", [Path(__file__).with_name("pico8_lex_witness.c")],
                            "-DLUA_USE_POSIX", f"-I{src}", f"-I{src / 'lua'}", f"-I{src / 'data'}",
                            WORK / "build/lib/libm0boy_p8_femto8.a", "-lm")
        os.environ["ASAN_OPTIONS"] = "detect_leaks=0:exitcode=77"
        looser, stricter = differential(exe, witness, soup,
                                        corpus(out, WORK / "build/bin/p8c"), args.seeds)
        for title, rows in (("only parser", looser), ("only witness", stricter)):
            for row in sorted(rows, key=len)[:args.show]:
                print(title, repr(row))
        # The one accepted difference: after a nested short form, the witness
        # forgets that the outer one also ends with its line.
        short = re.compile(rb"\b(if|while)\s*\(")
        assert not looser, looser[:3]
        unexplained = [c for c in stricter if len(short.findall(c)) < 2]
        assert not unexplained, unexplained[:3]


if __name__ == "__main__":
    main()
