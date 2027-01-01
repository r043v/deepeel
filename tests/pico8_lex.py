"""Check the PICO-8 lexer: dialect constructs, then (--witness) agreement with
the historical compiler on literals and on every corpus source."""
import argparse
import os
from pathlib import Path
import random
import subprocess
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from pico8_baseline import M0, ROOT, WORK
from pico8_synthetic import scenarios

CONVERTER = M0 / "recompiler/src/system/pico8"

# source, then the expected "spelling[:hex value]" of each token
STREAMS = [
    (b"a%b %c @d $e", "a % b % c @ d $ e"),
    (b"a\\b\\=2 x^^y^z x^^=1", "a \\ b \\= #00020000 x ^^ y ^ z x ^^= #00010000"),
    (b"a<<>b>><c>>>d<<e>>f", "a <<> b >>< c >>> d << e >> f"),
    (b"a>>>=1 a<<>=1 a>><=1 a<<=1 a>>=1",
     "a >>>= #00010000 a <<>= #00010000 a >><= #00010000 a <<= #00010000 a >>= #00010000"),
    (b"a+=1a-=1a*=1a/=1a%=1a|=1a&=1a..=b", "a += #00010000 a -= #00010000 a *= #00010000"
     " a /= #00010000 a %= #00010000 a |= #00010000 a &= #00010000 a ..= b"),
    (b"a!=b~=c~d<=e>=f==g<h>i=j", "a ~= b ~= c ~ d <= e >= f == g < h > i = j"),
    (b"1 ..2 ... ::l:: a.b:c{[1]=#d;e,f}", "#00010000 .. #00020000 ... :: l :: a . b : c { "
     "[ #00010000 ] = # d ; e , f }"),
    (b"x=1or 2and.5", "x = #00010000 or #00020000 and #00008000"),
    (b"a//=1\nb--[[c]]d --[=[\n]]\n]=] e --[=f\ng -[[x]]", "a b d e g - $x"),
    (b"?'hi'..b", "? $hi .. b"),
    (b"\x8b\x97_1 \x10a\x1f=\x7f", "\x8b\x97_1 \x10a\x1f = \x7f"),
    (b"if(a)b=1 else c=2", "if ( a ) b = #00010000 else c = #00020000"),
    (b"[[\r\nab\rc\n\rd]] [==[x]]y]==] a[b[1]]", "$ab\nc\nd $x]]y a [ b [ #00010000 ] ]"),
]
# value bits of number literals, as the historical compiler rounds them
NUMBERS = {
    "1": 0x00010000, "65535": 0xffff0000, "65536": 0, "32768": 0x80000000,
    "0.1": 0x00001999, ".5": 0x8000, "1.": 0x00010000, "0.99999999": 0xffff,
    "0.99999999999999999999": 0x00010000, "3.14159265": 0x0003243f,
    "1.00000762939453125": 0x00010000, "99999999999": 0xe7ff0000,
    "100000.5": 0x86a08000, "281474976710657": 0, "140737488355327.9": 0xffffe800,
    "0x1F.8": 0x001f8000, "0X.8": 0x8000, "0x8000": 0x80000000,
    "0x7fff.ffff": 0x7fffffff, "0x12345.6789a": 0x23456789, "0x1.fffff": 0x0001ffff,
    "0x0.ffffffffffffffffffff": 0xffff, "0x123456789abcdef01.8": 0xef018000,
    "0b11": 0x00030000, "0B.1": 0x8000, "0b1.1": 0x00018000,
    "0b111111111111111111111111111111111111.1": 0xffff8000,
}
STRINGS = {
    br'"a\*\#\-\|\+\^b"': b"a\1\2\3\4\5\6b",
    br'"\a\b\f\n\r\t\v\\\"' + br"\'" + b'"': b"\a\b\f\n\r\t\v\\\"'",
    br"'\x41\065\65a\10x\0'": b"AAAa\nx\0",
    b"'\\z  \n\r q'": b"q", b"'a\\\r\nb'": b"a\nb", b"'a\\\nb'": b"a\nb",
    b"[[\nab]]": b"ab", br"'\^w'": b"\6w", b"'\x8b\x01'": b"\x8b\x01",
}
# source, line and column of the error
BAD = [
    (b"1..2", 1, 1), (b"a=0x", 1, 3), (b"0x.", 1, 1), (b"0b2", 1, 1), (b"0b12", 1, 1),
    (b"1.5.5", 1, 1), (b"x\n 'a", 2, 2), (b"'a\nb'", 1, 1), (b"[[x", 1, 4),
    (b"--[[x", 1, 6), (b"[=a", 1, 1), (br"'\q'", 1, 2), (br"'\999'", 1, 2),
    (br"'\x4g'", 1, 2), (b"a ! b", 1, 3), (b"a`", 1, 2), (b"a\x01", 1, 2),
]


def compile_c(out, name, sources, *extra):
    exe = out / name
    subprocess.run(["clang", "-std=gnu11", "-O1", "-g", *sources, *extra, "-o", exe], check=True)
    return exe


def run(exe, chunks, *args):
    assert all(b"\0" not in c for c in chunks)
    done = subprocess.run([exe, *args], input=b"".join(c + b"\0" for c in chunks),
                          capture_output=True, check=True)
    return done.stdout


def lex(exe, chunks):
    """One list per chunk: ("error", line, col) or token tuples."""
    result, tokens = [], []
    for row in run(exe, chunks).split(b"\n")[:-1]:
        if not row:
            result.append(tokens)
            tokens = []
            continue
        f = row.split(b" ")
        if f[0] == b"error":
            tokens = ("error", int(f[1]), int(f[2]))
        else:
            tokens.append((f[0].decode(), int(f[1]), int(f[2]), int(f[3]), int(f[4]),
                           int(f[5]), f[6].decode()))
    assert len(result) == len(chunks)
    return result


def spelled(token):
    kind, value = token[0], token[6]
    if kind == "<number>":
        return "#" + value
    if kind in ("<name>", "<string>"):
        return ("$" if kind == "<string>" else "") + bytes.fromhex(value).decode("latin1")
    return kind


def constructs(exe):
    for (source, expected), tokens in zip(STREAMS, lex(exe, [s for s, _ in STREAMS])):
        got = " ".join(map(spelled, tokens[:-1]))
        assert got == expected, (source, got)
    for literal, tokens in zip(NUMBERS, lex(exe, [n.encode() for n in NUMBERS])):
        assert [t[0] for t in tokens] == ["<number>", "<eof>"], (literal, tokens)
        assert int(tokens[0][6], 16) == NUMBERS[literal], (literal, tokens[0][6])
    for literal, tokens in zip(STRINGS, lex(exe, list(STRINGS))):
        assert [t[0] for t in tokens] == ["<string>", "<eof>"], (literal, tokens)
        assert bytes.fromhex(tokens[0][6]) == STRINGS[literal], (literal, tokens[0][6])
    for (source, line, col), result in zip(BAD, lex(exe, [b[0] for b in BAD])):
        assert result == ("error", line, col), (source, result)
    flags = [[t[3] for t in r] for r in lex(exe, [b"a b\nc--x\nd e--[[\n]]f(g)"])]
    assert flags == [[0, 1, 3, 3, 1, 3, 0, 0, 0, 0]], flags
    print(len(STREAMS), "streams,", len(NUMBERS), "numbers,", len(STRINGS), "strings,",
          len(BAD), "errors verified")


def random_literals(rng, count):
    for _ in range(count):
        head = rng.choice(["", "", "0x", "0X", "0b"])
        digits = {"0b": "01", "": "0123456789"}.get(head, "0123456789abcdefABCDEF")
        body = "".join(rng.choice(digits) for _ in range(rng.randrange(0, 24)))
        if rng.random() < 0.6:
            at = rng.randrange(len(body) + 1)
            body = body[:at] + rng.choice([".", ".", ".", ".."]) + body[at:]
        yield (head + body).encode() or b"7"
    pieces = [b"a", b" ", b"1", b"\x8b", b"\x10", b"x", b"z", b"\\", b"\\\\", b"\\n",
              b"\\z", b"\\x", b"\\1", b"\\*", b"\\#", b"\\-", b"\\|", b"\\+", b"\\^",
              b"\\q", b"\\:", b"\\\n", b"\\\r", b"\n", b"\r", b"]", b"[", b"="]
    for _ in range(count):
        body = b"".join(rng.choice(pieces) for _ in range(rng.randrange(0, 8)))
        left, right = rng.choice([(b'"', b'"'), (b"'", b"'"), (b"[[", b"]]"), (b"[=[", b"]=]")])
        yield left + body + right


def differential(exe, witness, sources, seed, count):
    literals = list(random_literals(random.Random(seed), count))
    compared = 0
    expected = run(witness, literals).split(b"\n")
    for literal, tokens, answer in zip(literals, lex(exe, literals), expected):
        if isinstance(tokens, tuple):
            assert answer == b"error", (literal, answer)
        elif len(tokens) == 2 and tokens[0][4] == 0 and tokens[0][5] == len(literal):
            kind = {"<number>": "number", "<string>": "string"}.get(tokens[0][0])
            if not kind:
                continue
            assert answer.decode() == f"{kind} {tokens[0][6]}", (literal, answer, tokens[0][6])
        else:
            continue
        compared += 1
    names = list(sources)
    lexed = lex(exe, [sources[n] for n in names])
    literals, values, rebuilt, originals = [], [], [], []
    for name, tokens in zip(names, lexed):
        source = sources[name]
        assert not isinstance(tokens, tuple), (name, tokens)
        # Respell the source token by token, each on its line: the bytecode,
        # line numbers included, must not move.
        text, line = bytearray(), 1
        for kind, at, _, _, start, length, value in tokens[:-1]:
            lexeme = source[start:start + length]
            text += b"\n" * (at - line) + b" " + lexeme
            line = at + lexeme.replace(b"\r\n", b"\n").count(b"\n")
            if kind in ("<number>", "<string>"):
                literals.append(lexeme)
                values.append(f"{kind[1:-1]} {value}")
        originals.append(source)
        rebuilt.append(bytes(text))
    for literal, value, answer in zip(literals, values, run(witness, literals).split(b"\n")):
        assert answer.decode() == value, (literal, value, answer)
    a = run(witness, originals, "dump").split(b"\n")
    b = run(witness, rebuilt, "dump").split(b"\n")
    for name, x, y in zip(names, a, b):
        assert x == y, (name, x, y)
    compiled = sum(x != b"error" for x in a[:len(names)])
    print(compared, "random literals agree,", len(names), "sources with", len(literals),
          "literals,", compiled, "identical bytecode dumps")


def corpus(out, p8c):
    """Every source as the historical compiler receives it, prelude included."""
    carts = sorted((M0 / "roms/pico8").rglob("*.p8.png"))
    for name, source, _ in scenarios():
        path = out / (name + ".p8")
        path.write_text(source)
        carts.append(path)
    return {cart.name: subprocess.check_output([p8c, cart, "--lua"]) for cart in carts}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--witness", action="store_true",
                        help="needs the historical front end built in PICO8_WORK and ../femto8")
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--count", type=int, default=20000)
    args = parser.parse_args()
    WORK.mkdir(parents=True, exist_ok=True)
    out = Path(tempfile.mkdtemp(prefix="lex.", dir=WORK))
    print(out, flush=True)
    os.environ.update(ASAN_OPTIONS="detect_leaks=0:exitcode=77", UBSAN_OPTIONS="exitcode=78")
    exe = compile_c(out, "lex", [CONVERTER / "p8_lex.c", Path(__file__).with_suffix(".c")],
                    "-Wall", "-Wextra", "-Werror", "-I", CONVERTER,
                    "-fsanitize=address,undefined", "-fno-sanitize-recover=all")
    constructs(exe)
    if args.witness:
        src = ROOT.parent / "femto8/src"
        witness = compile_c(out, "witness", [Path(__file__).with_name("pico8_lex_witness.c")],
                            "-DLUA_USE_POSIX", f"-I{src}", f"-I{src / 'lua'}", f"-I{src / 'data'}",
                            WORK / "build/lib/libm0boy_p8_femto8.a", "-lm")
        differential(exe, witness, corpus(out, WORK / "build/bin/p8c"), args.seed, args.count)


if __name__ == "__main__":
    main()
