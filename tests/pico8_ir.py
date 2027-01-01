"""Check the PICO-8 intermediate representation: well-formed SSA on every
source, and (--witness) the same behaviour as the old virtual machine.

The evaluator below runs the printed form. After each call or allocation it
forgets every value that is not in the live set of the instruction, so that a
missing root or resume value fails."""
import argparse
import os
from pathlib import Path
import random
import sys
import tempfile

from pico8_lex import CONVERTER, compile_c, corpus, run
from pico8_baseline import ROOT, WORK
from pico8_scope import scoped_program

sys.setrecursionlimit(20000)


class Ins:
    def __init__(self, line):
        left, _, self.line = line.rpartition(" @")
        words = left.split()
        self.open = self.tail = False
        while words[-1] in ("open", "tail"):
            setattr(self, words.pop(), True)
        text = " ".join(words)
        self.live, self.args = None, []
        if text.endswith("}"):
            text, _, inside = text[:-1].rpartition(" {")
            self.live = [int(w[1:]) for w in inside.split()]
        if text.endswith("]"):
            text, _, inside = text[:-1].rpartition(" [")
            self.args = [int(w[1:]) for w in inside.split()]
        words = text.split()
        self.id, self.op, rest = int(words[0][1:]), words[2], words[3:]
        self.sub = rest.pop(0) if self.op in ("UNARY", "BINARY") else None
        self.values = [int(w[1:]) for w in rest if w[0] == "v"]
        self.numbers = [int(w) for w in rest if w[0] not in "vx"]
        self.text = bytes.fromhex(rest[0][1:]) if self.op == "STRING" else None

    def uses(self):
        return self.values + self.args


def load(text):
    """Functions as (params, {block: (preds, phis, code)}, entry)."""
    functions = []
    for line in text.splitlines():
        words = line.split()
        if words[0] == "function":
            functions.append({"params": int(words[3]), "blocks": {}, "entry": None})
        elif words[0] == "block":
            block = ([int(w) for w in words[3:]], [], [])
            functions[-1]["blocks"][int(words[1])] = block
            if functions[-1]["entry"] is None:
                functions[-1]["entry"] = int(words[1])
        else:
            ins = Ins(line)
            block[1 if ins.op == "PHI" else 2].append(ins)
    return functions


def targets(ins):
    return ins.numbers if ins.op in ("JUMP", "BRANCH") else []


def verify(functions):
    """Blocks end in one terminator, edges and predecessors agree, and every
    definition dominates its uses."""
    for f in functions:
        blocks = f["blocks"]
        edges = {b: [] for b in blocks}
        for b, (preds, phis, code) in blocks.items():
            assert [i.op in ("JUMP", "BRANCH", "RETURN") for i in code] == \
                [False] * (len(code) - 1) + [True], ("terminator", b)
            for t in targets(code[-1]):
                edges[t].append(b)
        for b, (preds, phis, code) in blocks.items():
            assert sorted(preds) == sorted(edges[b]), ("edges", b)
            assert all(len(p.args) == len(preds) for p in phis), ("phi", b)
        order, seen, stack = [], set(), [f["entry"]]
        while stack:
            b = stack.pop()
            if b not in seen:
                seen.add(b)
                order.append(b)
                stack.extend(targets(blocks[b][2][-1]))
        assert seen == set(blocks), "unreachable block kept"
        every = set(blocks)
        dom = {b: every for b in blocks}
        dom[f["entry"]] = {f["entry"]}
        changed = True
        while changed:
            changed = False
            for b in order[1:]:
                new = set.intersection(*(dom[p] for p in blocks[b][0])) | {b}
                if new != dom[b]:
                    dom[b], changed = new, True
        where = {}
        for b, (preds, phis, code) in blocks.items():
            for at, i in enumerate(phis):
                where[i.id] = (b, -1)
            for at, i in enumerate(code):
                where[i.id] = (b, at)
        for b, (preds, phis, code) in blocks.items():
            for p in phis:
                for pred, v in zip(preds, p.args):
                    assert where[v][0] in dom[pred], ("phi use", p.id, v)
            for at, i in enumerate(code):
                for v in i.uses() + (i.live or []):
                    d, index = where[v]
                    assert d in dom[b] and (d != b or index < at), ("use", i.id, v)


class Closure:
    def __init__(self, function, cells):
        self.function, self.cells = function, cells


class Table:
    def __init__(self):
        self.data, self.meta = {}, None

    def get(self, key):
        return self.data.get(key)

    def set(self, key, value):
        if value is None:
            self.data.pop(key, None)
        else:
            self.data[key] = value

    def length(self):
        n = 0
        while n + 1 in self.data:
            n += 1
        return n


def wrap(x):
    return (x + 32768) % 65536 - 32768


def truth(x):
    return x is not None and x is not False


def show(x):
    if x is None:
        return b"nil"
    if x is True or x is False:
        return b"true" if x else b"false"
    if type(x) is int:
        return b"%08x" % ((x << 16) & 0xffffffff)
    if type(x) is bytes:
        return b"'" + x
    return b"table" if isinstance(x, Table) else b"function"


def metamethod(x, event):
    return x.meta.get(event) if isinstance(x, Table) and x.meta else None


class Machine:
    def __init__(self, functions):
        self.functions, self.out, self.steps = functions, [], 0
        self.globals = Table()
        self.globals.set(b"log", self.log)
        self.globals.set(b"setmetatable", self.set_metatable)

    def log(self, args):
        self.out.append(b" ".join(map(show, args)) + b"\n")
        return []

    def set_metatable(self, args):
        args[0].meta = args[1]
        return [args[0]]

    def call(self, f, args):
        if isinstance(f, Closure):
            return self.execute(f, args)
        if callable(f):
            return f(args)
        handler = metamethod(f, b"__call")
        assert handler, ("call of", show(f))
        return self.call(handler, [f] + args)

    def first(self, f, args):
        result = self.call(f, args)
        return result[0] if result else None

    def index(self, t, k):
        value = t.get(k)
        if value is None:
            handler = metamethod(t, b"__index")
            if handler:
                return self.first(handler, [t, k])
        return value

    def store(self, t, k, v):
        handler = metamethod(t, b"__newindex")
        if handler and t.get(k) is None:
            self.call(handler, [t, k, v])
        else:
            t.set(k, v)

    def unary(self, op, a):
        if op == "not":
            return not truth(a)
        if op == "-":
            if type(a) is int:
                return wrap(-a)
            return self.first(metamethod(a, b"__unm"), [a, a])
        assert op == "#"
        handler = metamethod(a, b"__len")
        if handler:
            return self.first(handler, [a])
        return len(a) if type(a) is bytes else a.length()

    def binary(self, op, a, b):
        if op in ("==", "~="):
            same = type(a) is type(b) and (a == b if type(a) in (int, bytes, bool) else a is b)
            if not same and isinstance(a, Table) and isinstance(b, Table):
                handler = metamethod(a, b"__eq")
                if handler and handler is metamethod(b, b"__eq"):
                    same = truth(self.first(handler, [a, b]))
            return same == (op == "==")
        if op in (">", ">="):
            op, a, b = {">": "<", ">=": "<="}[op], b, a
        if op in ("<", "<="):
            if type(a) is type(b) and type(a) in (int, bytes):
                return a < b if op == "<" else a <= b
            event = b"__lt" if op == "<" else b"__le"
            return truth(self.first(metamethod(a, event) or metamethod(b, event), [a, b]))
        if op == "..":
            if all(type(x) in (int, bytes) for x in (a, b)):
                return b"".join(b"%d" % x if type(x) is int else x for x in (a, b))
            return self.first(metamethod(a, b"__concat") or metamethod(b, b"__concat"), [a, b])
        if type(a) is int and type(b) is int:
            if op == "%":
                return wrap(a % abs(b)) if b else 0
            return wrap({"+": a + b, "-": a - b, "*": a * b}[op])
        event = {"+": b"__add", "-": b"__sub", "*": b"__mul", "%": b"__mod"}[op]
        return self.first(metamethod(a, event) or metamethod(b, event), [a, b])

    def execute(self, closure, args):
        f = self.functions[closure.function]
        blocks, block, previous = f["blocks"], f["entry"], None
        v = {}
        while True:
            preds, phis, code = blocks[block]
            if phis:
                at = preds.index(previous)
                entering = [v[p.args[at]] for p in phis]
                for p, value in zip(phis, entering):
                    v[p.id] = value
            for i in code:
                self.steps += 1
                assert self.steps < 1000000, "runaway"
                op = i.op
                a = [v[x] for x in i.values]
                extra = [v[x] for x in i.args]
                if i.open:
                    extra[-1:] = extra[-1]
                if op == "NIL":
                    r = None
                elif op in ("TRUE", "FALSE"):
                    r = op == "TRUE"
                elif op == "NUMBER":
                    r = wrap(i.numbers[0] >> 16)
                elif op == "STRING":
                    r = i.text
                elif op == "PARAM":
                    n = i.numbers[0]
                    r = args[n] if n < len(args) else None
                elif op == "VARARG":
                    r = args[f["params"]:]
                elif op == "UNARY":
                    r = self.unary(i.sub, *a)
                elif op == "BINARY":
                    r = self.binary(i.sub, *a)
                elif op == "NEWTABLE":
                    r = Table()
                elif op == "INDEX":
                    r = self.index(*a)
                elif op == "STORE":
                    r = self.store(*a)
                elif op == "SETLIST":
                    for at, value in enumerate(extra):
                        a[0].set(i.numbers[0] + at, value)
                    r = None
                elif op == "CALL":
                    r = self.call(a[0], extra)
                elif op == "PICK":
                    n = i.numbers[0]
                    r = a[0][n] if n < len(a[0]) else None
                elif op == "CELL":
                    r = [a[0]]
                elif op == "UPCELL":
                    r = closure.cells[i.numbers[0]]
                elif op == "LOAD":
                    r = a[0][0]
                elif op == "SAVE":
                    r = a[0][0] = a[1]
                elif op == "CLOSURE":
                    r = Closure(i.numbers[0], extra)
                elif op == "FORNUM":
                    r = a[0]
                elif op == "FORTEST":
                    r = a[0] <= a[1] if a[2] > 0 else a[0] >= a[1]
                elif op == "FORMORE":
                    n = a[0] + a[2]
                    r = n == wrap(n) and (n <= a[1] if a[2] > 0 else n >= a[1])
                elif op == "FORNEXT":
                    r = wrap(a[0] + a[1])
                elif op == "JUMP":
                    previous, block = block, i.numbers[0]
                    break
                elif op == "BRANCH":
                    previous, block = block, i.numbers[0 if truth(a[0]) else 1]
                    break
                elif op == "RETURN":
                    return extra
                v[i.id] = r
                if i.live is not None:
                    v = {x: v[x] for x in i.live if x in v} | {i.id: r}


def evaluate(text):
    functions = load(text)
    machine = Machine(functions)
    machine.execute(Closure(0, [[machine.globals]]), [])
    return b"".join(machine.out)


# ---- programs whose output depends on the order of evaluation ----

PRELUDE = """local shadow = {}
local mt
mt = {
 __index = function(t, k) log("index", k) return shadow[k] end,
 __newindex = function(t, k, v) log("newindex", k, v) shadow[k] = v end,
 __add = function(a, b) log("add") return 3 end,
 __sub = function(a, b) log("sub") return 4 end,
 __mul = function(a, b) log("mul") return 5 end,
 __concat = function(a, b) log("concat") return "c" end,
 __unm = function(a) log("unm") return 6 end,
 __len = function(a) log("len") return 7 end,
 __lt = function(a, b) log("lt") return true end,
 __le = function(a, b) log("le") return false end,
 __eq = function(a, b) log("eq") return true end,
 __call = function(self, x) log("call", x) return x, 8 end,
}
proxy = setmetatable({}, mt)
other = setmetatable({}, mt)
"""
# written with each of the shapes whose order the dialect decides
FIXED = [
    "g = 1 local function f() g = 10 return 1 end g += f() log(g)",
    "local a = 1 local function f() a = 10 return 1 end a += f() log(a)",
    "local u = 1 local function h() local function f() u = 10 return 1 end u += f() end h() log(u)",
    "local a = 1 local function f() a = 10 return 1 end log(a + f(), f() + a)",
    "local s = 'x' local function f() s = 'y' return 'z' end log(s .. f())",
    "local t = {k = 1} local o = t local function f() t = {k = 5} return 1 end t.k += f() log(t.k, o.k)",
    "local t, k = {1, 2}, 1 local function f() k = 2 return 9 end t[k] += f() log(t[1], t[2], k)",
    "local t, i = {}, 1 i, t[i] = i + 1, 20 log(i, t[1], t[2])",
    "local t = {} local old = t t, t.x = {}, 2 log(old.x, t.x)",
    "local u = {} local v = u local function h() local function f() u = {} return 1 end u.x = f() end h() log(u.x, v.x)",
    "local u = {1} local function h() local function f() u = {2} return 1 end return u[f()] end log(h())",
    "local function two() return 1, 2 end local t = {two(), two()} log(#t, t[1], t[2], t[3])",
    "local function two() return 1, 2 end local t = {two(), (two())} log(#t)",
    "local function v(...) local a, b = ... return select_, a, b, ... end log(v(1, 2, 3))",
    "local f = {} for i = 1, 3 do local j = i f[i] = function() j += 10 return i, j end end log(f[1]()) log(f[3]())",
    "local i, f = 0, {} repeat local j = i i += 1 f[i] = function() return j end until j >= 2 log(f[1](), f[2](), f[3]())",
    "local n = 0 ::top:: n += 1 local m = n if n < 4 then goto top end log(n, m)",
    "for i = 32766, 32767 do log(i) end",
    "for i = -32768, -32766 do log(i) end for i = -32767, -32768, -1 do log(i) end for i = 1, 1, 32767 do log(i) end",
    "for i = 32767, 32766, -1 do log(i) end for i = 1, 2, 0 do log(i) end local n = 0 for i = 2, 1, 0 do n += 1 if n > 3 then break end log(i) end",
    "for i = 3, 1, -1 do if i == 2 then goto skip end log(i) ::skip:: end",
    "local function it(s, c) if c < s then return c + 1, c * 2 end end for a, b in it, 3, 0 do log(a, b) end",
    "local o = {n = 1} function o:inc(d) self.n += d return self end log(o:inc(2):inc(3).n)",
    "log(nil or 1, false and 2, 1 and nil, nil or false or 'z')",
    "local function fact(n) if n == 0 then return 1 end return n * fact(n - 1) end log(fact(6))",
    "while true do break end log(1) do return end log(2)",
    PRELUDE + "proxy.a = 1 log(proxy.a, proxy + 1, 1 - proxy, -proxy, #proxy, proxy .. 'a', proxy < other, proxy > other, proxy <= other, proxy >= other, proxy == other, proxy ~= other, proxy(4))",
    PRELUDE + "local i = 0 local function n() i += 1 log('n', i) return i end proxy[n()], proxy[n()] = n(), n()",
    PRELUDE + "local t = {[proxy.a or 'x'] = proxy.b or 2, proxy.c or 3, proxy.d or 4} log(t.x, t[1], t[2])",
]


def ordered_program(rng):
    """Random statements over numbers that functions change behind their back."""
    names = ["a", "b", "c"]
    head = ["local a, b, c, t = 1, 2, 3, {1, 2, 3, k = 4}", "g = 5",
            "local function bump() a = (a + 1) % 50 b = (b + 2) % 50 g = (g + 3) % 50 return 1 end",
            "local function swap() t = {b, a, 2, k = c} c = (c + 5) % 50 return 2 end",
            "local function pair() bump() return a, b end"]

    def expression(depth):
        choice = rng.randrange(12 if depth < 3 else 5)
        if choice == 0:
            return str(rng.randrange(1, 4))
        if choice == 1:
            return rng.choice(names)
        if choice == 2:
            return "g"
        if choice == 3:
            return rng.choice(["bump()", "swap()", "t.k", "t[1]"])
        if choice == 4:
            return "t[%s]" % rng.choice(["1", "2", "bump()", "swap()"])
        if choice == 5:
            return "((%s %s %s) and 1 or 2)" % (
                expression(depth + 1), rng.choice(["<", "<=", "==", "~="]), expression(depth + 1))
        if choice == 6:
            return "(%s and %s or %s)" % (expression(depth + 1), expression(depth + 1),
                                          expression(depth + 1))
        return "(%s %s %s) %% 50" % (expression(depth + 1), rng.choice("+-*"),
                                     expression(depth + 1))

    def target():
        return rng.choice(names + ["g", "t.k", "t[1]", "t[2]", "t[bump()]", "t[swap()]"])

    def statements(depth, counter, in_loop):
        out = []
        for _ in range(rng.randrange(1, 5)):
            choice = rng.randrange(11 if depth < 3 else 5)
            if choice == 0:
                out.append("%s = %s" % (target(), expression(0)))
            elif choice == 1:
                out.append("%s %s= %s" % (target(), rng.choice("+-*"), expression(0)))
            elif choice == 2:
                out.append("%s, %s = %s, %s" % (target(), target(), expression(0), expression(0)))
            elif choice == 3:
                out.append("%s, %s, %s = %s, pair()" % (target(), target(), target(), expression(0)))
            elif choice == 4:
                out.append("log(a, b, c, g, t[1], t[2], t.k, %s)" % expression(0))
            elif choice == 5:
                out.append("if %s < %s then %s elseif %s == 1 then %s else %s end" %
                           (expression(1), expression(1), statements(depth + 1, counter, in_loop),
                            expression(1), statements(depth + 1, counter, in_loop),
                            statements(depth + 1, counter, in_loop)))
            elif choice == 6:
                name = "i%d" % depth
                body = statements(depth + 1, counter, True)
                if rng.randrange(2):
                    body += " local function h() %s += 1 return %s end log(h(), %s)" % (name, name, name)
                if rng.randrange(3) == 0:
                    body += " if a % 2 == 0 then break end"
                out.append("for %s = 1, %d do %s end" % (name, rng.randrange(0, 4), body))
            elif choice == 7:
                name = "w%d" % depth
                out.append("local %s = 0 while %s < %d do %s += 1 %s end" %
                           (name, name, rng.randrange(0, 4), name,
                            statements(depth + 1, counter, True)))
            elif choice == 8:
                name = "r%d" % depth
                out.append("local %s = 0 repeat %s += 1 local q = %s %s until q >= %d" %
                           (name, name, name, statements(depth + 1, counter, True),
                            rng.randrange(1, 4)))
            elif choice == 9:
                keep = rng.sample(names, 2)
                out.append("do local %s = %s, %s %s log(%s, %s) end" %
                           (", ".join(keep), expression(0), expression(0),
                            statements(depth + 1, counter, in_loop), keep[0], keep[1]))
            else:
                counter[0] += 1
                label = "l%d" % counter[0]
                out.append("do local n = 0 ::%s:: n += 1 %s if n < %d then goto %s end end" %
                           (label, statements(depth + 1, counter, False), rng.randrange(1, 4), label))
        return " ".join(out)

    return "\n".join(head + [statements(0, [0], False),
                             "log(a, b, c, g, t[1], t[2], t[3], t.k)"])


def lower(exe, sources):
    chunks = [s if isinstance(s, bytes) else s.encode() for s in sources]
    return run(exe, chunks).split(b"\0")[:-1]


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--witness", action="store_true",
                        help="compare the behaviour with the old virtual machine")
    parser.add_argument("--seeds", type=int, default=2000)
    args = parser.parse_args()
    (WORK / "tmp").mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=WORK / "tmp") as temporary:
        out = Path(temporary)
        exe = compile_c(out, "ir", [CONVERTER / n for n in
                        ("p8_lex.c", "p8_parse.c", "p8_scope.c", "p8_ir.c", "p8_ir_print.c")]
                        + [Path(__file__).with_name("pico8_ir.c")],
                        "-Wall", "-Wextra", "-Werror", "-I", CONVERTER,
                        "-fsanitize=address,undefined", "-fno-sanitize-recover")
        programs = FIXED + [ordered_program(random.Random(n)) for n in range(args.seeds)]
        lowered = lower(exe, programs)
        shapes = [scoped_program(random.Random(n)) for n in range(args.seeds)]
        for text in lowered + lower(exe, shapes):
            assert not text.startswith(b"error"), text
            verify(load(text.decode()))
        traces = []
        for program, text in zip(programs, lowered):
            try:
                traces.append(evaluate(text.decode()))
            except Exception:
                print("--- program\n%s\n--- ir\n%s" % (program, text.decode()), file=sys.stderr)
                raise
        print("pico8_ir: %d programs well formed and evaluated, %d lines of trace"
              % (len(programs) + len(shapes), sum(t.count(b"\n") for t in traces)))
        if args.witness:
            src = ROOT.parent / "femto8/src"
            old = compile_c(out, "witness", [Path(__file__).with_name("pico8_ir_witness.c")],
                            "-DLUA_USE_POSIX", f"-I{src}", f"-I{src / 'lua'}", f"-I{src / 'data'}",
                            WORK / "build/lib/libm0boy_p8_femto8.a", "-lm")
            os.environ["ASAN_OPTIONS"] = "detect_leaks=0"
            sources = list(corpus(out, WORK / "build/bin/p8c").values())
            # the parser's refusals are checked by pico8_parse.py
            accepted = [t for t in lower(exe, sources) if not t.startswith(b"error")]
            for text in accepted:
                verify(load(text.decode("latin1")))
            print("pico8_ir: %d of %d corpus sources parsed, all well formed"
                  % (len(accepted), len(sources)))
            expected = []
            for at in range(0, len(programs), 100):
                chunks = [p.encode() for p in programs[at:at + 100]]
                expected += run(old, chunks).split(b"\0")[:-1]
            bad = [n for n, (x, y) in enumerate(zip(traces, expected)) if x != y]
            for n in bad[:3]:
                print("--- program\n%s\n--- ir\n%s\n--- witness\n%s" %
                      (programs[n], traces[n].decode("latin1"), expected[n].decode("latin1")))
            assert len(expected) == len(programs) and not bad, "%d programs differ" % len(bad)
            print("pico8_ir: same trace as the old virtual machine on %d programs" % len(programs))


if __name__ == "__main__":
    main()
