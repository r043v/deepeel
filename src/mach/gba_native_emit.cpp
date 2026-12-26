// gba_native_emit.cpp: the C of the modules compiled during the exploration.
//
// A step is one instruction as gba_step runs it, with the address, the width and the
// instruction known: nothing is decoded any more. A block is the straight run the kernel
// does not look at, up to the instruction it steps in at: the registers it touches stay
// in local variables, the flags are written only where they are read, and the cycles of
// the run are added at its end (the bus cannot reach an event meanwhile: the block looks
// before entering). Every instruction the fast path does not run itself ends the block
// and keeps its step.
#include "gba_native_emit.h"
#include "emitter.h"
#include <algorithm>
#include <cstdio>
#include <cstring>

using namespace m0boy::armv4t;

namespace {

std::string hx(uint32_t v) { return fmt("0x%xu", v); }
std::string num(unsigned v) { return std::to_string(v); }

struct Ins {
    uint32_t pc, word;
    bool thumb;
    Armv4tArm a;
    Armv4tThumb t;
    unsigned size() const { return thumb ? 2u : 4u; }
};

// What the fast path of a block runs itself.
struct Fast {
    enum Kind { None, Alu, Product, Load, Store, Constant } kind = None;
    Armv4tArmOp op = A4_MOV;
    int rd = -1, rn = -1, rm = -1, rs = -1;   // registers; -1: none; 15: the pc
    unsigned shift = 0, cond = 14, amount = 0;
    uint32_t imm = 0;
    bool flags = false, accumulate = false;
    unsigned size = 0, sign = 0;
    bool pre = true, up = true, writeback = false;
    unsigned internal = 0;            // cycles the instruction takes by itself, at most
};

Fast decode(const Ins &i) {
    Fast f;
    if (i.thumb) {
        const auto &t = i.t;
        const int none = T4_NONE;
        switch (t.op) {
        case T4_LSL: case T4_LSR: case T4_ASR:
            f.kind = Fast::Alu; f.op = A4_MOV; f.rd = t.rd; f.rm = t.rn; f.shift = t.op - T4_LSL;
            f.amount = (unsigned)t.imm; f.flags = true;
            break;
        case T4_ADD: case T4_SUB: case T4_MOV: case T4_CMP:
        case T4_AND: case T4_EOR: case T4_LSL_REG: case T4_LSR_REG: case T4_ASR_REG: case T4_ADC:
        case T4_SBC: case T4_ROR: case T4_TST: case T4_NEG: case T4_CMP_REG: case T4_CMN:
        case T4_ORR: case T4_BIC: case T4_MVN: {
            static const Armv4tArmOp ops[] = {A4_ADD, A4_SUB, A4_MOV, A4_CMP, A4_AND, A4_EOR, A4_MOV, A4_MOV, A4_MOV,
                                              A4_ADC, A4_SBC, A4_MOV, A4_TST, A4_SUB, A4_CMP, A4_CMN, A4_ORR, A4_MUL, A4_BIC, A4_MVN};
            const unsigned k = t.op - T4_ADD;
            f.kind = Fast::Alu; f.op = ops[k]; f.flags = true;
            f.rd = f.op == A4_CMP || f.op == A4_TST || f.op == A4_CMN ? -1 : t.rd;
            f.rn = t.rn == none ? -1 : t.rn;
            f.rm = t.rm == none ? -1 : t.rm;
            f.imm = (uint32_t)t.imm;
            if ((k >= 6 && k <= 8) || k == 11) {   // a shift by a register: the value is shift(r[rn], r[rm])
                f.shift = k == 11 ? (unsigned)A4_ROR : k - 6; f.rs = f.rm; f.rm = t.rn; f.rn = -1; f.internal = 1;
            }
            break;
        }
        case T4_ADD_HI: case T4_CMP_HI: case T4_MOV_HI:
            if (t.rd == 15) break;
            f.kind = Fast::Alu; f.op = t.op == T4_ADD_HI ? A4_ADD : t.op == T4_CMP_HI ? A4_CMP : A4_MOV;
            f.rd = t.op == T4_CMP_HI ? -1 : t.rd; f.rn = t.rn == none ? -1 : t.rn; f.rm = t.rm; f.flags = t.op == T4_CMP_HI;
            break;
        case T4_MUL:
            f.kind = Fast::Product; f.rd = t.rd; f.rs = t.rd; f.rm = t.rm; f.flags = true; f.internal = 4;
            break;
        case T4_ADDRESS:
            if (t.rn == 13) {
                f.kind = Fast::Alu; f.op = A4_ADD; f.rd = t.rd; f.rn = 13; f.imm = (uint32_t)t.imm;
                break;
            }
            f.kind = Fast::Constant; f.rd = t.rd; f.imm = ((i.pc + 4) & ~3u) + (uint32_t)t.imm;
            break;
        case T4_ADJUST_SP:
            f.kind = Fast::Alu; f.op = A4_ADD; f.rd = f.rn = t.rd; f.imm = (uint32_t)t.imm;
            break;
        case T4_STR: case T4_STRH: case T4_STRB: case T4_LDRSB: case T4_LDR: case T4_LDRH: case T4_LDRB: case T4_LDRSH: {
            if (t.rm != none) break;
            const bool load = t.op != T4_STR && t.op != T4_STRH && t.op != T4_STRB;
            f.kind = load ? Fast::Load : Fast::Store;
            f.rd = t.rd; f.rn = t.rn; f.imm = (uint32_t)t.imm;
            f.size = t.op == T4_LDR || t.op == T4_STR ? 4u : t.op == T4_STRH || t.op == T4_LDRH || t.op == T4_LDRSH ? 2u : 1u;
            f.sign = t.op == T4_LDRSB || t.op == T4_LDRSH;
            f.internal = load ? 1u : 0u;
            break;
        }
        default: break;
        }
    } else {
        const auto &a = i.a;
        if (a.cond != 14) return f;
        if (a.op <= A4_MVN && a.rd != 15 && !a.user) {
            f.kind = Fast::Alu; f.op = a.op; f.cond = a.cond; f.flags = a.flags;
            f.rd = a.rd == A4_NONE ? -1 : a.rd;
            f.rn = a.rn == A4_NONE ? -1 : a.rn;
            f.rm = a.rm == A4_NONE ? -1 : a.rm;
            f.rs = a.rs == A4_NONE ? -1 : a.rs;
            f.shift = a.shift; f.amount = a.amount; f.imm = a.imm;
            f.internal = f.rs >= 0 ? 1u : 0u;
        } else if ((a.op == A4_MUL || a.op == A4_MLA) && a.rd != 15 && a.rn != 15 && a.rs != 15 && a.rm != 15) {
            // the others read the program counter as it stands in the step, which the block does not hold
            f.kind = Fast::Product; f.cond = a.cond; f.flags = a.flags; f.rd = a.rd; f.rm = a.rm; f.rs = a.rs;
            f.rn = a.op == A4_MLA ? a.rn : -1; f.accumulate = a.op == A4_MLA; f.internal = 5;
        } else if (a.op >= A4_STR && a.op <= A4_LDRSH && a.rd != 15 && a.pre && !a.writeback) {
            const bool load = a.op != A4_STR && a.op != A4_STRB && a.op != A4_STRH;
            f.kind = load ? Fast::Load : Fast::Store;
            f.cond = a.cond; f.rd = a.rd; f.rn = a.rn; f.rm = a.rm == A4_NONE ? -1 : a.rm;
            f.imm = a.imm; f.shift = a.shift; f.amount = a.amount;
            f.size = a.op == A4_STR || a.op == A4_LDR ? 4u : a.op == A4_STRH || a.op == A4_LDRH || a.op == A4_LDRSH ? 2u : 1u;
            f.sign = a.op == A4_LDRSB || a.op == A4_LDRSH;
            f.pre = a.pre; f.up = a.up; f.writeback = a.writeback;
            f.internal = load ? 1u : 0u;
        }
    }
    // An address known at the recompilation has to be in one of the two RAMs.
    if ((f.kind == Fast::Load || f.kind == Fast::Store) && f.rn == 15 && f.rm < 0) {
        const uint32_t base = i.thumb ? (i.pc + 4) & ~3u : i.pc + 8;
        const uint32_t at = i.thumb || f.up ? base + f.imm : base - f.imm;
        if ((at >> 24) != 2 && (at >> 24) != 3) f.kind = Fast::None;
    }
    return f;
}

bool access(const Fast &f) { return f.kind == Fast::Load || f.kind == Fast::Store; }
bool writes_flags(const Fast &f) { return f.flags && (f.kind == Fast::Alu || f.kind == Fast::Product); }

// The instruction reads the flags: its condition, a carry in, or the shifter carry it keeps.
bool reads_flags(const Fast &f) {
    if (f.cond != 14 || f.shift == A4_RRX) return true;
    if (f.kind == Fast::Product) return f.flags;
    if (f.kind != Fast::Alu) return false;
    switch (f.op) {
    case A4_ADC: case A4_SBC: case A4_RSC: return true;
    case A4_ADD: case A4_SUB: case A4_RSB: case A4_CMP: case A4_CMN: return false;
    default: return f.flags;  // Logical operations preserve V even when the shifter replaces C.
    }
}

// The cycles the instruction takes by itself (gba_arm_internal, gba_thumb_internal), evaluated
// before the body: a register is read as it is then. `variable`: a value, not a constant.
std::pair<std::string, bool> internal_expr(const Ins &i) {
    if (i.thumb) {
        const auto &t = i.t;
        if (t.op == T4_MUL) return {fmt("gba_multiply_cycles(cpu->r[%u], 1)", unsigned(t.rd)), true};
        if ((t.op >= T4_LSL_REG && t.op <= T4_ASR_REG) || t.op == T4_ROR || t.op == T4_LDM || t.op == T4_POP ||
            (t.op >= T4_LDRSB && t.op <= T4_LDRSH))
            return {"1", false};
        return {"", false};
    }
    const auto &a = i.a;
    if (a.op <= A4_MVN) return a.rs == A4_NONE ? std::make_pair(std::string(""), false) : std::make_pair(std::string("1"), false);
    if (a.op >= A4_MUL && a.op <= A4_SMLAL)
        return {fmt("gba_multiply_cycles(cpu->r[%u], %d) + %u", unsigned(a.rs), a.op != A4_UMULL && a.op != A4_UMLAL,
                    unsigned(a.op >= A4_UMULL) + unsigned(a.op == A4_MLA || a.op == A4_UMLAL || a.op == A4_SMLAL)), true};
    if (((a.op >= A4_LDR && a.op <= A4_LDRSH) && a.op != A4_STRB && a.op != A4_STRH) || a.op == A4_LDM ||
        a.op == A4_SWP || a.op == A4_SWPB)
        return {"1", false};   // the loads, not the byte and halfword stores
    return {"", false};
}

// The instruction hands the pipeline to another address once its condition passes:
// gba_fetched refills it then. (A Thumb branch on a condition does so when it is taken.)
bool redirects(const Ins &i) {
    if (i.thumb) {
        switch (i.t.op) {
        case T4_SWI: case T4_INVALID: case T4_BL_LOW: case T4_BX: return true;
        case T4_MOV_HI: case T4_ADD_HI: return i.t.rd == 15;
        case T4_POP: case T4_LDM: return (i.t.list & 0x8000) != 0 || !(i.t.list & 255);   // an empty list holds the program counter
        case T4_BRANCH: return i.t.cond == 14;
        default: return false;
        }
    }
    const auto &a = i.a;
    if (a.cond == 15) return false;   // never executed
    switch (a.op) {
    case A4_B: case A4_BL: case A4_BX: case A4_SWI: case A4_INVALID:
    case A4_MCR: case A4_MRC: case A4_CDP: case A4_STC: case A4_LDC: return true;
    case A4_LDM: return (a.list & 0x8000) != 0;
    case A4_LDR: case A4_LDRB: case A4_LDRH: case A4_LDRSB: case A4_LDRSH: return a.rd == 15;
    default: return a.op <= A4_MVN && a.rd == 15;
    }
}

std::string step_name(unsigned u, unsigned k) { return fmt("s%u_%u", u, k); }

// A step: the constants it hands to the shared functions of the module, and its code.
struct Step { std::string constants, text; };

// The transfers go through one function of the module with the instruction decoded in a
// constant: a step stays small enough for the compiler to write thousands per second.
std::string share(const std::string &body, const std::string &name, std::string &constants) {
    static const struct { const char *call, *type, *shared; const char *fields; } kinds[] = {
        {"armv4t_arm_memory(cpu, &bus, (Armv4tArm){", "Armv4tArm", "dp_arm_memory"},
        {"armv4t_thumb_memory(cpu, &bus, (Armv4tThumb){", "Armv4tThumb", "dp_thumb_memory"},
        {"armv4t_coprocessor(cpu, &bus, (Armv4tArm){", "Armv4tArm", "dp_coprocessor"},
    };
    std::string out = body;
    for (const auto &kind : kinds) {
        for (size_t at = out.find(kind.call); at != std::string::npos; at = out.find(kind.call, at + 1)) {
            const size_t open = at + strlen(kind.call) - 1, close = out.find('}', open);
            if (close == std::string::npos || out.compare(close, 6, "}, pc))") != 0) continue;
            const std::string c = "c_" + name;
            constants += fmt("static const %s %s = {%s};\n", kind.type, c.c_str(), out.substr(open + 1, close - open - 1).c_str());
            out.replace(at, close + 5 - at, fmt("%s(cpu, &%s, pc)", kind.shared, c.c_str()));
        }
    }
    // A Thumb word of a known shape: the same road (gba_thumb_word builds the decoded instruction).
    for (size_t at = out.find("gba_thumb_word(cpu, pc, "); at != std::string::npos; at = out.find("gba_thumb_word(cpu, pc, ", at + 1)) {
        const size_t close = out.find(')', at);
        std::vector<std::string> f;
        size_t p = at + strlen("gba_thumb_word(cpu, pc, ");
        for (;;) {
            const size_t q = out.find_first_of(",)", p);
            f.push_back(out.substr(p, q - p));
            if (out[q] == ')') break;
            p = q + 2;
        }
        if (f.size() != 4) continue;
        const std::string c = "c_" + name;
        constants += fmt("static const Armv4tThumb %s = {%s, %s, 0, %s, %s, T4_NONE, 14};\n", c.c_str(), f[0].c_str(), f[3].c_str(),
                         f[1].c_str(), f[2].c_str());
        out.replace(at, close + 1 - at, fmt("dp_thumb_memory(cpu, &%s, pc)", c.c_str()));
    }
    return out;
}

Step step_text(const Ins &i, const std::string &name, bool rom) {
    Step out;
    const uint32_t pc = i.pc;
    const unsigned size = i.size();
    const bool conditional = !i.thumb && i.a.cond != 14 && i.a.cond != 15;
    out.text = fmt("static inline Armv4tExit %s_h(Armv4tState *cpu) {\n    const uint32_t pc = %s;\n%s}\n",
                   name.c_str(), hx(pc).c_str(), share(handler(i.thumb, i.word, "gba_", "A4_NEXT"), name, out.constants).c_str());
    std::string body;
    const auto internal = internal_expr(i);
    if (internal.second) body += "internal = " + internal.first + "; ";
    const std::string cycles = internal.second ? "internal" : internal.first;
    body += name + "_h(&g->cpu)";
    if (!cycles.empty()) body += "; if (" + cycles + ") gba_idle(g, " + hx(pc) + ", " + cycles + ")";
    if (i.thumb && i.t.op == T4_BRANCH && i.t.cond != 14)
        body += fmt("; if (armv4t_pass(%u, cpu->cpsr)) gba_refill(g)", unsigned(i.t.cond));
    else if (redirects(i))
        body += "; gba_refill(g)";
    out.text += fmt("DP_STEP int %s(GbaBus *g) {\n    Armv4tState *cpu = &g->cpu;\n    int e = dp_enter(g, %s, %u);\n    if (e != 2) return e;\n",
                    name.c_str(), hx(pc).c_str(), size);
    // Code in RAM may have been rewritten since the recompilation: the DMA of the fetch can do it.
    if (!rom)
        out.text += fmt("    if (gba_load(g->%s + 0x%xu, %u) != %s) { gba_fetched(g, %s, %u); return -1; }\n",
                        pc >> 24 == 3 ? "iwram" : "ewram", pc & (pc >> 24 == 3 ? 0x7fffu : 0x3ffffu), size,
                        hx(i.word).c_str(), hx(pc).c_str(), size);
    if (pc < 0x4000u) out.text += "    g->bios_latch = gba_open_bus(g);\n";   // the firmware only shows its last instruction
    if (internal.second) out.text += "    unsigned internal;\n";
    // The common execution advances the program counter before the instruction, which sees it as pipelined.
    out.text += fmt("    cpu->r[15] = %s;\n", hx(pc + size).c_str());
    out.text += conditional ? "    if (armv4t_pass(" + num(i.a.cond) + ", cpu->cpsr)) { " + body + "; }\n" : "    " + body + ";\n";
    out.text += "    ++g->steps;\n    return 1;\n}\n";
    return out;
}

// -- blocks ------------------------------------------------------------------------

// The registers of a segment: one written in it lives in a local variable until the end.
struct Locals {
    std::vector<int> defined;
    bool has(int r) const { return std::find(defined.begin(), defined.end(), r) != defined.end(); }
    std::string reg(int r) const { return has(r) ? fmt("r%d", r) : fmt("cpu->r[%d]", r); }
    void define(int r) { if (r >= 0 && !has(r)) defined.push_back(r); }
    std::string spill() const {
        std::string out;
        for (int r : defined) out += fmt("cpu->r[%d] = r%d; ", r, r);
        return out;
    }
};

// The first operand of an arithmetic instruction, and the second one as the shifter gives it.
struct Operand { std::string a, value; bool shifted = false; };

Operand operand(const Ins &i, const Fast &f, const Locals &loc) {
    Operand o;
    // What the pc reads as here: the Thumb handlers see pc + 4, the ARM ones pc + 8, or 12 with a registered shift.
    const uint32_t visible = i.pc + (i.thumb ? 4u : f.rs >= 0 ? 12u : 8u);
    o.a = f.rn < 0 ? "0u" : f.rn == 15 ? hx(visible) : loc.reg(f.rn);
    if (f.rm < 0) {   // an immediate: its carry is its top bit when a rotation built it, the old one otherwise
        const bool rotated = !i.thumb && f.amount != 0;
        o.value = fmt("(Armv4tShift){%s, %s}", hx(f.imm).c_str(), rotated ? (f.imm >> 31 ? "A4_C" : "0u") : "f & A4_C");
        return o;
    }
    std::string m = f.rm == 15 ? hx(visible) : loc.reg(f.rm);
    std::string count = f.rs < 0 ? num(f.amount) + "u" :
                        fmt("(%s & 255u)", f.rs == 15 ? hx(i.pc + 8).c_str() : loc.reg(f.rs).c_str());
    o.value = fmt("armv4t_shift(%s, %u, %s, f)", m.c_str(), f.shift, count.c_str());
    o.shifted = true;
    return o;
}

// The address a load or a store goes to, and what the base becomes when it is written back.
void address(const Ins &i, const Fast &f, const Locals &loc, std::string &at, std::string &writeback) {
    const bool thumb = i.thumb;
    const std::string base = f.rn == 15 ? (thumb ? fmt("(%s & ~3u)", hx(i.pc + 4).c_str()) : hx(i.pc + 8)) : loc.reg(f.rn);
    std::string end;
    if (thumb || f.rm < 0) end = fmt("%s %c %s", base.c_str(), thumb || f.up ? '+' : '-', hx(f.imm).c_str());
    else {
        std::string m = f.rm == 15 ? hx(i.pc + 8) : loc.reg(f.rm);
        end = fmt("%s %c armv4t_shift(%s, %u, %uu, f).value", base.c_str(), f.up ? '+' : '-', m.c_str(), f.shift, f.amount);
    }
    at = thumb || f.pre ? end : base;
    if (!thumb && (!f.pre || f.writeback) && (f.kind == Fast::Store || f.rd != f.rn)) writeback = loc.reg(f.rn) + " = " + end + "; ";
}

// One instruction of a segment. In RAM, a load or a store whose address is elsewhere, or a store
// that would rewrite the block itself, writes `leave` back and goes to its own step `k`: the
// cycles are the local ones until then. `timed`: the cycles are counted here (in the cartridge
// the fetch of the next instruction sets the date).
std::string instruction(const Ins &i, const Fast &f, Locals &loc, bool materialize, bool timed,
                        const std::string &leave, unsigned k, uint32_t first, uint32_t span) {
    const auto slow = fmt("{ %s cpu->r[15] = %s; g->now += cyc; goto slow_%u; }", leave.c_str(), hx(i.pc).c_str(), k);
    std::string body;
    switch (f.kind) {
    case Fast::Alu: {
        const Operand o = operand(i, f, loc);
        if (f.rd < 0) {   // a comparison writes the flags only
            if (materialize)
                body = fmt("f = (f & ~A4_NZCV) | armv4t_alu(%u, %s, %s, f).nzcv;\n", unsigned(f.op), o.a.c_str(), o.value.c_str());
        } else {
            loc.define(f.rd);
            const std::string dst = loc.reg(f.rd);
            if (f.flags)
                body = fmt("{ Armv4tResult v = armv4t_alu(%u, %s, %s, f); %s = v.value; %s}\n", unsigned(f.op), o.a.c_str(),
                           o.value.c_str(), dst.c_str(), materialize ? "f = (f & ~A4_NZCV) | v.nzcv; " : "");
            else if (f.op == A4_MOV && !o.shifted) body = fmt("%s = %s;\n", dst.c_str(), hx(f.imm).c_str());
            else if (f.op == A4_MOV) body = fmt("%s = %s.value;\n", dst.c_str(), o.value.c_str());
            else body = fmt("%s = armv4t_alu(%u, %s, %s, f).value;\n", dst.c_str(), unsigned(f.op), o.a.c_str(), o.value.c_str());
        }
        if (timed && f.internal) body += "cyc += 1; ";
        break;
    }
    case Fast::Product: {
        std::string p;
        if (i.thumb) {
            p = fmt("%s * %s", loc.reg(f.rs).c_str(), loc.reg(f.rm).c_str());
            if (timed) body = "cyc += gba_multiply_cycles(" + loc.reg(f.rs) + ", 1); ";
        } else {
            p = fmt("%s * %s", loc.reg(f.rm).c_str(), loc.reg(f.rs).c_str());
            if (f.accumulate) p += " + " + loc.reg(f.rn);
            if (timed) body = fmt("cyc += gba_multiply_cycles(%s, 1) + %u; ", loc.reg(f.rs).c_str(), f.accumulate ? 1u : 0u);
        }
        loc.define(f.rd);
        body += fmt("{ uint32_t p = %s; %s = p; %s} ", p.c_str(), loc.reg(f.rd).c_str(),
                    !materialize ? "" : i.thumb ? "f = (f & ~A4_NZCV) | armv4t_nz(p) | (f & (A4_C | A4_V)); " :
                                                 "f = (f & ~(A4_N | A4_Z)) | armv4t_nz(p); ");
        break;
    }
    case Fast::Constant:
        loc.define(f.rd);
        body = fmt("%s = %s; ", loc.reg(f.rd).c_str(), hx(f.imm).c_str());
        break;
    case Fast::Load: case Fast::Store: {
        std::string at, writeback;
        address(i, f, loc, at, writeback);
        const std::string sz = f.sign && f.size == 2 ? "sz" : num(f.size) + "u";
        body = fmt("{ uint32_t a = %s; ", at.c_str());
        if (f.sign && f.size == 2) body += "unsigned sz = a & 1 ? 1u : 2u; ";   // the ARM7 reads a byte off alignment
        if (f.kind == Fast::Load) {
            loc.define(f.rd);
            body += fmt("uint32_t v; unsigned c = dp_ram_load(g, a, %s, &v);\n  if (!c) %s\n  cyc += c + %u; %s = armv4t_load_value(v, %s, %u, a); %s} ",
                        sz.c_str(), slow.c_str(), f.internal, loc.reg(f.rd).c_str(), sz.c_str(), f.sign, writeback.c_str());
        } else {
            // A store into the code of the block itself would run stale instructions.
            body += fmt("if (((a & %s) - %s) < %u) %s\n  unsigned c = dp_ram_store(g, a, %s, %s);\n  if (!c) %s\n  cyc += c; %s} ",
                        hx(first >> 24 == 3 ? 0xff007fffu : 0xff03ffffu).c_str(),
                        hx(first & (first >> 24 == 3 ? 0xff007fffu : 0xff03ffffu)).c_str(), span, slow.c_str(), sz.c_str(), loc.reg(f.rd).c_str(), slow.c_str(), writeback.c_str());
        }
        break;
    }
    default: break;
    }
    return f.cond != 14 ? fmt("if (armv4t_pass(%u, f)) { %s}\n", f.cond, body.c_str()) : body;
}

// A straight run the block runs itself, between two steps or from its entry to its end.
struct Segment {
    unsigned begin, end;
    std::vector<int> defined;            // the registers written, in order
    std::vector<bool> materialize;       // the instructions whose flags are written
    bool reads = false, writes = false;  // the flags: read, written where they are read
};

// Where the flags have to be exact: before an instruction that may leave to its step, before
// the next one that writes them without reading them, and at the end of the run.
Segment analyse(const std::vector<Ins> &ins, const std::vector<Fast> &fast, unsigned begin, unsigned end, bool leaving) {
    Segment s;
    s.begin = begin; s.end = end;
    std::vector<bool> live(end - begin + 1, false);
    live[end - begin] = true;
    s.materialize.assign(end - begin, false);
    for (unsigned k = end; k-- > begin;) {
        const bool after = live[k + 1 - begin], writes = writes_flags(fast[k]), reads = reads_flags(fast[k]);
        s.materialize[k - begin] = writes && after;
        bool before = reads || (!writes && after);
        if (leaving && access(fast[k])) before = true;
        live[k - begin] = before;
        s.reads = s.reads || reads;
        s.writes = s.writes || writes;
        if (fast[k].rd >= 0 && std::find(s.defined.begin(), s.defined.end(), fast[k].rd) == s.defined.end())
            s.defined.push_back(fast[k].rd);
    }
    std::reverse(s.defined.begin(), s.defined.end());
    return s;
}

std::string block_text(unsigned u, unsigned start, const std::vector<Ins> &ins, const std::vector<Fast> &fast, bool rom) {
    const unsigned n = (unsigned)fast.size();
    const bool thumb = ins[0].thumb;
    const unsigned size = ins[0].size();
    const auto pc = [&](unsigned k) { return hx(k < n ? ins[k].pc : ins[n - 1].pc + size); };   // k <= n
    const auto region = [&](unsigned k) { return (ins[k].pc + 2u * size) >> 24; };   // of the fetch
    std::string out = fmt("static int b%u_%u(GbaBus *g) {\n    Armv4tState *cpu = &g->cpu;\n", u, start);
    // Halted, or an interrupt request the processor could take or has to look at, or the mGBA
    // count of the prefetch: the steps look at each instruction.
    out += "    if (g->halted || g->irq_high || g->credit || (g->attention & GBA_IRQ)) goto slow_0;\n";
    if (!rom) {
        // The run cannot reach an event: its cycles are its own until the end.
        unsigned upper = 0;
        for (unsigned k = 0; k < n; k++) {
            const bool iwram = region(k) == 3 || region(k) == 0;
            upper += (iwram ? 1u : thumb ? 3u : 6u) + fast[k].internal;
            if (access(fast[k])) upper += fast[k].size == 4 ? 6u : 3u;
        }
        out += fmt("    if ((int32_t)(g->now + %uu - g->next) >= 0) goto slow_0;\n", upper);
        // Code in RAM may have been rewritten since the recompilation.
        const bool iwram = region(0) == 3;
        const unsigned mask = iwram ? 0x7fffu : 0x3ffffu;
        std::string bytes;
        for (unsigned k = 0; k < n; k++)
            for (unsigned j = 0; j < size; j++)
                bytes += fmt("0x%02x,", (ins[k].word >> (8 * j)) & 255);
        out += fmt("    static const unsigned char expected[] = {%s};\n"
                   "    if (memcmp(g->%s + 0x%xu, expected, sizeof expected)) goto slow_0;\n",
                   bytes.c_str(), iwram ? "iwram" : "ewram", ins[0].pc & mask);
    }
    const uint32_t first = ins[0].pc, span = n * size;
    {
        const unsigned k = 0, stop = n;
        const Segment s = analyse(ins, fast, k, stop, !rom);
        const unsigned len = s.end - s.begin;
        // The flags are handed to the shifter and the ALU even where they read none: the compiler drops what is not read.
        std::string open = (!rom ? "uint32_t cyc = 0; " : "") + std::string("uint32_t f = cpu->cpsr; ");
        for (int r : s.defined) open += fmt("uint32_t r%d = cpu->r[%d]; ", r, r);
        if (rom)
            out += fmt("    if ((g->sequential && g->next_fetch != %s) || !gba_rom_run(g, %s, %u, %u)) goto slow_0;\n",
                       pc(k).c_str(), pc(k).c_str(), size, len);
        out += "    { " + open + "\n";
        Locals loc;
        bool written = false;
        for (unsigned j = s.begin; j < s.end; j++) {
            std::string leave = loc.spill();
            if (written) leave += "cpu->cpsr = f; ";
            out += "      " + instruction(ins[j], fast[j], loc, s.materialize[j - s.begin], !rom, leave, j, first, span) + "\n";
            if (!rom) out += fmt("      cyc += %u;\n", region(j) == 3 ? 1u : thumb ? 3u : 6u);
            written = written || s.materialize[j - s.begin];
        }
        out += "      " + loc.spill();
        if (s.writes) out += "cpu->cpsr = f; ";
        out += rom ? "}\n" : "g->now += cyc; }\n";
    }
    // The state of the fetch is the one of the last instruction run.
    out += fmt("    cpu->r[15] = %s; g->last_fetch = %s; g->fetch_size = %u; g->next_fetch = %s; g->sequential = %u;\n"
               "    g->steps += %u; return %u;\n",
               pc(n).c_str(), pc(n - 1).c_str(), size, pc(n).c_str(), access(fast[n - 1]) ? 0u : 1u, n, n);
    // A deadline or a changed word returns control after one precise step.
    out += fmt("slow_0: return %s(g);\n", step_name(u, start).c_str());
    for (unsigned k = 1; k < n; k++) {
        if (!access(fast[k])) continue;
        out += fmt("slow_%u: g->steps += %u; g->last_fetch = %s; g->fetch_size = %u; "
                   "g->next_fetch = %s; g->sequential = %u; return %u;\n",
                   k, k, pc(k - 1).c_str(), size, pc(k).c_str(), access(fast[k - 1]) ? 0u : 1u, k);
    }
    return out + "}\n";
}
} // namespace

std::string gba_native_module(const std::vector<GbaNativeUnit> &units) {
    std::string out = "/* Generated by deepeel: the blocks of a Game Boy Advance program. */\n"
                      "#include \"gba_native_code.h\"\n#include <string.h>\n"
                      "#define DP_STEP static __attribute__((noinline))\n"
                      "struct dp_unit { int (*step)(GbaBus *); int (*block)(GbaBus *); unsigned length; };\n\n"
                      "/* What precedes every instruction, as gba_step runs it: 0 the processor sleeps, 1 an interrupt is taken,\n"
                      "   2 the instruction runs. */\n"
                      "GBA_SHARED int dp_enter(GbaBus *g, uint32_t pc, unsigned size) {\n"
                      "    if (g->halted && !gba_wake(g)) return 0;\n"
                      "    if (armv4t_interrupt(&g->cpu, gba_irq_line(g), 0)) {\n"
                      "        gba_advance(g, gba_fetch_cycles(g, pc + 2 * size, size, g->sequential && pc == g->next_fetch));\n"
                      "        gba_refill(g);\n"
                      "        return 1;\n"
                      "    }\n"
                      "    gba_fetch(g, pc, size);\n"
                      "    return 2;\n"
                      "}\n"
                      "/* What the common processor runs from an instruction decoded in a constant. */\n"
                      "GBA_SHARED Armv4tExit dp_arm_memory(Armv4tState *cpu, const Armv4tArm *t, uint32_t pc) {\n"
                      "    Armv4tBus bus = gba_cpu_bus(cpu);\n"
                      "    return gba_exit(cpu, armv4t_arm_memory(cpu, &bus, *t, pc));\n"
                      "}\n"
                      "GBA_SHARED Armv4tExit dp_thumb_memory(Armv4tState *cpu, const Armv4tThumb *t, uint32_t pc) {\n"
                      "    Armv4tBus bus = gba_cpu_bus(cpu);\n"
                      "    return gba_exit(cpu, armv4t_thumb_memory(cpu, &bus, *t, pc));\n"
                      "}\n"
                      "GBA_SHARED Armv4tExit dp_coprocessor(Armv4tState *cpu, const Armv4tArm *t, uint32_t pc) {\n"
                      "    Armv4tBus bus = gba_cpu_bus(cpu);\n"
                      "    return gba_exit(cpu, armv4t_coprocessor(cpu, &bus, *t, pc));\n"
                      "}\n\n";
    std::string constants, code, table;
    for (unsigned u = 0; u < units.size(); u++) {
        const auto &unit = units[u];
        std::vector<Ins> ins;
        for (uint32_t word : unit.words)
            ins.push_back({unit.pc + (uint32_t)ins.size() * (unit.thumb ? 2u : 4u), word, unit.thumb,
                           armv4t_arm(word), armv4t_thumb((uint16_t)word)});
        // A precise instruction (for example MMIO) separates two independent
        // spans. Publish both in this batch, without recompiling the suffix.
        unsigned next = 0;
        for (unsigned k = 0; k < ins.size(); k++) {
            const Step step = step_text(ins[k], step_name(u, k), unit.rom);
            constants += step.constants;
            code += step.text;
            std::vector<Fast> fast;
            if (k >= next && unit.pc >= 0x4000u) {
                for (unsigned j = k; j + 1 < ins.size() && fast.size() < 64; j++) {
                    const Fast f = decode(ins[j]);
                    if (f.kind == Fast::None || (unit.rom && (f.internal || access(f)))) break;
                    const uint32_t fetch = ins[j].pc + 2 * ins[j].size();
                    if ((fetch >> 24) != (unit.pc >> 24)) break;
                    if (j != k && (unit.rom ? !(fetch & 0x1ffff) :
                        !(ins[j].pc & (unit.pc >> 24 == 3 ? 0x7fffu : 0x3ffffu)))) break;
                    fast.push_back(f);
                }
            }
            if (fast.size() >= 2) {
                next = k + (unsigned)fast.size();
                code += block_text(u, k, std::vector<Ins>(ins.begin() + k, ins.begin() + next), fast, unit.rom);
                table += fmt("    { %s, b%u_%u, %u },\n", step_name(u, k).c_str(), u, k, next - k);
            } else table += fmt("    { %s, 0, 0 },\n", step_name(u, k).c_str());
        }
    }
    out += constants + "\n" + code;
    out += "\nconst struct dp_unit dp_units[] = {\n" + table + "};\n";
    out += fmt("unsigned dp_count(void) { return %u; }\n", (unsigned)units.size());
    out += "unsigned dp_abi(void) { return (unsigned)(sizeof(GbaBus) ^ sizeof(GbaNativeView) * 2654435761u); }\n";
    return out;
}
