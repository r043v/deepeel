"""Add optional timing hooks to the i386 Snes9x reference build."""

import sys
from pathlib import Path


def replace(text, anchor, replacement):
    if text.count(anchor) != 1:
        raise ValueError(f"Snes9x reference source changed near {anchor!r}")
    return text.replace(anchor, replacement)


def insert(text, anchor, hook):
    return replace(text, anchor, hook + anchor)


def timing_macro():
    return (".macro DP_REF_SMP_TIMING\n"
            "\tcmpl $0, dp_ref_timing_enabled\n\tje 1f\n"
            "\tSAVE_CYCLES\n\tccall dp_ref_smp_timing\n1:\n.endm\n")


def main(source, output, kind):
    text = Path(source).read_text()
    if kind == "cpu":
        text = insert(text, "\taddl MemSpeed, CYCLES\n\n\t// S9xUnpackStatus",
                      "\tcmpl $0, dp_ref_timing_enabled\n\tje 1f\n"
                      "\tSTORE_REGISTERS\n\tccall dp_ref_cpu_timing\n\tLOAD_REGISTERS\n1:\n")
        anchor = "\tjg .L12\n"
        text = replace(text, anchor + "#ifdef DEBUGGER",
                       anchor + "\tDP_REF_SMP_TIMING\n#ifdef DEBUGGER")
        text = insert(text, ".globl MainAsmLoop", timing_macro())
        if "g_bill:" not in text:
            text = insert(text, ".globl MainAsmLoop",
                          ".bss\n.align 8\n.globl g_bill\ng_bill: .quad 0\n.text\n")
            text = replace(text, ".nosoundsync:\n\tmovl H_Max,%eax\n\tsubl %eax, Cycles\n",
                           ".nosoundsync:\n\tccall S9xTraceLineHook\n"
                           "\tmovl H_Max,%eax\n\tsubl %eax, Cycles\n"
                           "\taddl %eax,g_bill\n\tadcl $0,g_bill+4\n"
                           "\tcmpl $0,Cycles\n\tjns 1f\n"
                           "\tmovl Cycles,%ecx\n\taddl %ecx,g_bill\n"
                           "\tadcl $-1,g_bill+4\n1:\n")
    elif kind == "cpuops":
        text = replace(text, ".WAITExecAPU:\n", ".WAITExecAPU:\n\tDP_REF_SMP_TIMING\n")
        # Instrument the distinct APU loop expanded by every CPUShutdown branch.
        header = Path(source).with_name("asmops.h").read_text()
        header = replace(header, ".CPUShutdownAPUExecLoop\\K:\n",
                                ".CPUShutdownAPUExecLoop\\K:\n\tDP_REF_SMP_TIMING\n")
        Path(output).with_name("asmops-timing.h").write_text(header)
        text = replace(text, '#include "asmops.h"', '#include "asmops-timing.h"\n' + timing_macro())
    elif kind == "dma":
        anchor = "    APU_EXECUTE ();"
        text = replace(text, anchor,
                            "    if (IAPU.APUExecuting)\n"
                            "        while (APU.Cycles <= CPU.Cycles) {\n"
                            "            dp_ref_smp_timing();\n"
                            "            APU_EXECUTE1();\n"
                            "        }")
        text = 'extern "C" void dp_ref_smp_timing();\n' + text
    elif kind == "movie":
        if "S9xMovieFrameHook" not in text:
            text = insert(text, "static bool8 movie_reset_processed",
                          "void (*S9xMovieFrameHook)(uint32 frame) = NULL;\n")
            anchor = "\t\t\t\tMovie.CurrentFrame++;"
            text = replace(text, anchor, anchor +
                           "\n\t\t\t\tif (S9xMovieFrameHook) S9xMovieFrameHook(Movie.CurrentFrame);")
            anchor = "\t\t\t\t++Movie.CurrentFrame;"
            text = replace(text, anchor, anchor +
                           "\n\t\t\t\tif (S9xMovieFrameHook) S9xMovieFrameHook(Movie.CurrentFrame);")
        anchor = "\tdefault:\n\t\tS9xUpdateFrameCounter();\n\t\tbreak;\n\t}\n}"
        text = replace(text, anchor, anchor.replace("\n\t\tbreak;",
            "\n\t\tif (S9xMovieFrameHook) S9xMovieFrameHook(0);\n\t\tbreak;"))
    elif kind == "ppu":
        for unit in ("CPU", "PPU"):
            for name, result, args, call in (
                (f"S9xGet{unit}", "uint8", "uint16 Address", "Address"),
                (f"S9xSet{unit}", "void", "uint8 value, uint16 Address", "value, Address"),
            ):
                # Keep the original operation and trace its actual return value.
                anchor = f"{result} {name} ("
                text = replace(text, anchor, f"static {result} trace_inner_{name} (")
                wrapper = f"{result} {name} ({args}) {{\n"
                if result == "uint8":
                    wrapper += (f"    const uint8 value = trace_inner_{name}({call});\n"
                                "    dp_ref_io_timing(Address, value, 0);\n"
                                "    return value;\n")
                else:
                    wrapper += ("    dp_ref_io_timing(Address, value, 1);\n"
                                f"    trace_inner_{name}({call});\n")
                text += "\n" + wrapper + "}\n"
        text = ('extern "C" void dp_ref_io_timing(unsigned, unsigned, int);\n'
                + text)
    else:
        raise ValueError(f"unknown source kind: {kind}")
    Path(output).write_text(text)


if __name__ == "__main__":
    main(*sys.argv[1:])
