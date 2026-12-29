"""Seeded 68000 control flow, checked against --interp with full and sparse coverage."""
import random
import re
import shutil
import sys
from pathlib import Path

from drp_desync import run_traced
from fixtures.common import md_rom
from fixtures.neogeo import _asm, _long, neogeo_boot, save_neogeo
from md_wram_chain import result as md_result
from ng_banks_chain import ENV, cov_rows, result as ng_result, run


def generate(cart, md, seed, *, redirect=False):
    rng = random.Random(seed)
    if md:
        rom, ram = md_rom(0x4000), 0xFF0000
        _asm(rom, 0x78, 0, 0x700)
        # Disable further VBlank requests before returning to the program.
        _asm(rom, 0x700, 0x33FC, 0x8144, 0xC0, 4, 0x4E73)
        pc = _asm(rom, 0x200, 0x33FC, 0x8164, 0xC0, 4, 0x4E72, 0x2000, 0x46FC, 0x2700)
    else:
        rom, pc = neogeo_boot()
        ram = 0x100000

    # The redirected IRQ sets X in the stacked SR. Both paths must return the same X.
    extend = 0x10 if seed & 1 else 0
    _asm(rom, pc - 2, 0x2003 | (0 if redirect else extend))
    short_call = pc
    if seed & 1:
        # Only redirect the injected IRQ. Boot VBlanks stack a different PC.
        # CMPI.L #target,2(A7) / BNE.S rte / MOVE.L #alternate,2(A7)
        # EORI.W #$10,(A7) / RTE
        _asm(rom, 0x708, 0x0CAF, 0, pc + 0x62, 2, 0x660C, 0x2F7C, 0, 0x720, 2,
             0x0A57, 0x10, 0x4E73)
        _asm(rom, 0x720, 0x70FF, 0x4E75)  # MOVEQ #-1,D0 / RTS
    # Separate regions for short and word BSR, each with a normal return.
    # Observation skips redirection. Keep the same flags but a distinct D0 on odd seeds.
    _asm(rom, pc + 0x62, 0x70FE if seed & 1 else 0x7000, 0x4E75)  # MOVEQ #-2 or #0,D0
    _asm(rom, 0x600, 0x7202, 0x4E75)
    pc = _asm(rom, pc, 0x6160)
    # Branch to failure on wrong N or Z before anything overwrites MOVEQ's CCR.
    # Negative: BPL / BEQ. Zero: BNE / BMI.
    for branch in ((0x6A00, 0x6700) if seed & 1 else (0x6600, 0x6B00)):
        pc = _asm(rom, pc, branch, 0x900 - pc - 2)
    # Bcc preserves CCR. Snapshot X/V/C before masking and comparing in D5.
    # MOVE SR,D5 / ANDI.W #$13,D5 / CMPI.W #extend,D5 / BNE.W fail
    pc = _asm(rom, pc, 0x40C5, 0x0245, 0x13, 0x0C45, extend)
    pc = _asm(rom, pc, 0x6600, 0x900 - pc - 2)
    pc = _asm(rom, pc, 0x6100, 0x600 - (pc + 2))

    # Absolute short and PC-relative JSR. Check both effects before reusing D2.
    _asm(rom, 0x500, 0x7403, 0x4E75)  # MOVEQ #3,D2
    _asm(rom, 0x550, 0x5282, 0x4E75)  # ADDQ.L #1,D2
    pc = _asm(rom, pc, 0x7400, 0x4eb8, 0x500, 0x4eba, 0x550 - (pc + 8))
    pc = _asm(rom, pc, 0x0C82, 0, 4)
    pc = _asm(rom, pc, 0x6600, 0x900 - pc - 2)

    # Alternate forward JSR and backward BSR across two regions. Count every
    # return in D4, including those resumed through the dispatcher.
    # Test the counter once per pair so 17 calls fit in a full MD slice.
    _asm(rom, 0xA00, 0x4EBA, 0xFE, 0x5284, 0x4E75)
    _asm(rom, 0xB00, 0x5343, 0x6704, 0x6100, -0x106, 0x5284, 0x4E75)
    pc = _asm(rom, pc, 0x7623, 0x7800, 0x4EB8, 0xA00, 0x0C84, 0, 70)
    pc = _asm(rom, pc, 0x6600, 0x900 - pc - 2)

    # Each block writes one word into a sequential log. Shuffle both placement
    # and transfer kind, keeping a finite path and at least two of each kind.
    blocks = rng.sample(range(0x1000, 0x3000, 64), 12)
    kinds = ['jump', 'stack', 'patch'] * 4
    rng.shuffle(kinds)
    code = ram + 0x800
    pc = _asm(rom, pc, 0x41F9, *_long(ram), 0x23FC, 0x303C, 0, *_long(code),
              0x33FC, 0x4E75, *_long(code + 4))  # MOVE.W #imm,D0 / RTS
    pc = _asm(rom, pc, 0x4EF9, 0, blocks[0])
    assert pc <= short_call + 0x62, "main program overlaps short BSR target"
    words = rng.sample(range(65536), len(blocks))
    for at, target, kind, word in zip(blocks, blocks[1:] + [0x800], kinds, words):
        if kind == 'patch':
            at = _asm(rom, at, 0x33FC, word, *_long(code + 2), 0x4EB9, *_long(code))
        else:
            at = _asm(rom, at, 0x303C, word)
        at = _asm(rom, at, 0x30C0)  # MOVE.W D0,(A0)+
        if kind == 'stack':
            # Replace the JSR return address in place. Normal return fails.
            _asm(rom, at, 0x4EB9, 0, at + 10, 0x4E72, 0x2700, 0x2EBC, 0, target, 0x4E75)
        else:
            _asm(rom, at, 0x43F9, 0, target, 0x4ED1)  # LEA target,A1 / JMP (A1)

    pc = 0x800
    for i, word in enumerate(words):
        pc = _asm(rom, pc, 0x0C79, word, *_long(ram + i * 2))
        pc = _asm(rom, pc, 0x6600, 0x900 - pc - 2)
    passed = _asm(rom, pc, 0x4E72, 0x2700)
    _asm(rom, 0x900, 0x4E72, 0x2700)
    if md:
        cart.write_bytes(rom)
    else:
        save_neogeo(cart, rom)
    return passed, blocks, short_call


def schedule_irq(project, md, short_call):
    # Both the interpreter and native code use this copy of the scheduler.
    if md:
        path = project / 'src/md_full_cpu.c'
        anchor = '        if (latency && !m->stopped) {'
        # MD latches the request before the BSR and takes it after one instruction.
        hook = f"""        if (m->pc == {short_call}u) {{
            m->vdp_reg[1] |= 0x20u;
            m->irq_pending = 1;
        }}
""" + anchor
    else:
        path = project / 'neogeo/runtime/neogeo.c'
        anchor = '    ng68k_run(&m->main, slice);'
        # Schedule VBlank at the end of a one-instruction CPU slice.
        hook = f"""    const int flow_call = m->main.cpu.pc == {short_call}u;
    ng68k_run(&m->main, flow_call ? 1u : slice);
    if (flow_call) s->irq |= 4u;"""
    source = path.read_text()
    assert source.count(anchor) == 1, path
    path.write_text(source.replace(anchor, hook))


def probe_calls(path, source, short_call):
    guard = b'if (M68K_OVER || depth_ >= 16u) {'
    for pc, name in ((short_call, b'before'), (short_call + 0x62, b'target'),
                     (short_call + 2, b'return'), (0x700, b'irq'), (0x720, b'alternate'),
                     (0x722, b'rts')):
        label = b'L_%06x:' % pc
        source = source.replace(label, label + br' fprintf(stderr, "flow-' + name + br'=%x\n", m->a[7]);')
    for pc in (short_call, 0x720):
        label = b'L_%06x:' % pc
        source = source.replace(label, label + br' fprintf(stderr, "flow-ccr=%x\n", sr_ & 31u);')
    resume = b'L_%06x:' % (short_call + 2)
    source = source.replace(resume, resume + br' fprintf(stderr, "flow-d0=%x\n", m->d[0]);')
    source = source.replace(guard, guard + br' fprintf(stderr, "flow-yield-%s=%x\n", M68K_OVER ? "budget" : "depth", m->a[7]);')
    path.write_bytes(b'#include <stdio.h>\n' + source)


def check(deepeel, recomp, system, root, seed):
    md = system == 'md'
    work = root / system / str(seed)
    shutil.rmtree(work, ignore_errors=True)
    work.mkdir(parents=True)
    cart = work / ('flow.md' if md else 'flow.zip')
    passed, blocks, short_call = generate(cart, md, seed)
    full, thin = work / 'full.cov', work / 'thin.cov'
    limits = ['--max-total', '200000', '--max-steps', '2000'] if md else []
    run(deepeel, system, 'explore', cart, '--observe', *limits,
        '--attract-frames', '2' if md else '30', '--cov', full)
    # MD observation records the interrupted PC for the first handler instruction.
    # Include the known vector target explicitly in both translation profiles.
    if md and 0x700 not in cov_rows(full):
        with full.open("a") as out:
            out.write("00 0700 21 1\n")
    # Observation has no injected IRQ, so supply the handler's untaken edge.
    if seed & 1:
        observed = cov_rows(full)
        with full.open("a") as out:
            for addr in (0x712, 0x71A, 0x720, 0x722):
                if addr not in observed:
                    out.write(f"00 {addr:04x} 21 1\n")
    assert set(blocks) <= cov_rows(full).keys(), cov_rows(full)
    # All generated blocks are in compact ROM bank zero.
    def keep(line, omitted):
        fields = line.split()
        return not (len(fields) >= 4 and fields[0].strip('0') == '' and
                    int(fields[1], 16) & 0x3FFF in omitted)

    def sparse(path, omitted):
        path.write_text(''.join(line for line in full.read_text().splitlines(True) if keep(line, omitted)))
        assert not omitted & cov_rows(path).keys()

    sparse(thin, set(blocks[::2]))
    cases = [(full, "full", set()), (thin, "thin", set()), (thin, "port", set())]
    if seed & 1:
        # Exercise interpreter transitions at RTE, MOVEQ and RTS.
        for tag, omitted in (("port_native_rts", {0x720}), ("port_interp_rts", {0x722}),
                             ("port_fallback", {0x720, 0x722}), ("port_interp_rte", {0x71E})):
            profile = work / (tag + ".cov")
            sparse(profile, set(blocks[::2]) | omitted)
            assert {0x71E, 0x720, 0x722} - omitted <= cov_rows(profile).keys()
            cases.append((profile, tag, omitted))
        # Only the initial SR immediate differs from the observed program.
        irq_cart = work / ('irq' + cart.suffix)
        layout = generate(irq_cart, md, seed, redirect=True)
        assert layout == (passed, blocks, short_call)
    for cov, tag, omitted in cases:
        port = tag.startswith("port")
        print(system, seed, tag, cov, flush=True)
        project, build = work / tag, work / (tag + '_build')
        options = ['--system', 'megadrive', '--output-prefix', 'md', '--rom-external'] if md else ['--system', system]
        if port:
            options.append("--md-port" if md else "--neogeo-port")
        image = irq_cart if port and seed & 1 else cart
        run(recomp, image, *options, '--target', 'pc', '--coverage', cov, '-o', project)
        if port:
            schedule_irq(project, md, short_call)
            header, = project.rglob("m68k_interp.h")
            marker = b"++m->fallback_hits;"
            source = header.read_bytes()
            assert source.count(marker) == 1
            probe = (br' if (m->pc == 0x%xu) fprintf(stderr, "flow-d0=%%x\n", m->d[0]);'
                     % (short_call + 2))
            probe += (br' if (m->pc == 0x%xu || m->pc == 0x720) fprintf(stderr, "flow-ccr=%%x\n", m->sr & 31u);'
                      % short_call)
            if omitted:
                probe += br' if (m->pc == 0x71e || m->pc == 0x720 || m->pc == 0x722) fprintf(stderr, "flow-step%x=%x\n", m->pc, m->a[7]);'
            header.write_bytes(b'#include <stdio.h>\n' + source.replace(marker, marker + probe))
        calls = []
        for path in (project / ("src" if md else "native")).rglob("*.c"):
            source = path.read_bytes()
            sites = source.count(b"/* direct call")
            assert source.count(b"M68K_OVER || depth_ >= 16u") == sites, path
            assert source.count(b"depth_ + 1u") == sites, path
            if sites:
                probe_calls(path, source, short_call)
            calls.extend(re.findall(rb"/\* (0x(?:6160|6100|4eb8|4eba)u) \*/[^/]*?/\* direct call", source))
        expected = [b"0x4eb8u", b"0x4ebau", b"0x6100u", b"0x6160u"]
        expected.extend([b"0x4eb8u", b"0x4ebau", b"0x6100u"])
        assert sorted(calls) == (sorted(expected) if port else []), (project, calls)
        run('cmake', '-G', 'Ninja', '-S', project, '-B', build, '-DCMAKE_BUILD_TYPE=Release', '-DM0BOY_LTO=OFF')
        run('cmake', '--build', build, '--parallel', '4')
        cmd = [build / 'md_pc', '--rom', image, '--save', project / 'flow.sav'] if md else [build / 'neogeo_host', image]
        traces = run_traced(deepeel, project, cmd + ['--frames', '2' if md else '4'], ENV)
        native, interp = map(md_result if md else ng_result, traces)
        boot_rtes = 0
        if port:
            # Check MOVEQ before the caller can overwrite D0, including in the oracle.
            for mode, trace in zip(('native', 'interp'), traces):
                flags = re.findall(r'flow-ccr=([0-9a-f]+)', trace)
                assert flags == (['3', '13'] if seed & 1 else ['3']), (project, mode, flags)
                values = re.findall(r'flow-d0=([0-9a-f]+)', trace)
                assert values == ['ffffffff' if seed & 1 else '0'], (project, mode, values)
            events = re.findall(r'flow-(before|irq|yield-budget|target|alternate|rts|step71e|step720|step722|return|yield-depth)=([0-9a-f]+)', traces[0])
            # Every boot IRQ also returns through the shared RTE.
            interp_rte = 0x71E in omitted
            while events and events[0][0] == 'irq':
                irq_sp = events.pop(0)[1]
                if interp_rte:
                    assert events and events[0] == ('step71e', irq_sp), events
                    events.pop(0)
                    boot_rtes += 1
            if interp_rte:
                print("boot RTE", boot_rtes, flush=True)
            assert events and events[0][0] == 'before', events
            reasons = [k for k, _ in events]
            print("budget", reasons.count("yield-budget"), "depth", reasons.count("yield-depth"), flush=True)
            route = ['target']
            if seed & 1:
                route = ['step720' if 0x720 in omitted else 'alternate',
                         'step722' if 0x722 in omitted else 'rts']
            sp = int(events[0][1], 16)
            expected_stack = [('before', sp), ('yield-budget', sp - 4), ('irq', sp - 10)]
            if interp_rte:
                expected_stack.append(('step71e', sp - 10))
            expected_stack.extend((k, sp - 4) for k in route)
            expected_stack.append(('return', sp))
            assert [k for k in reasons if not k.startswith('yield-')] == [
                k for k, _ in expected_stack if not k.startswith('yield-')], events
            assert [(k, int(v, 16)) for k, v in events[:len(expected_stack)]] == expected_stack, events
            assert 'yield-depth' in reasons, events
        assert interp[0] == passed, (interp, passed)
        if md:
            assert native[:2] == interp[:2] == (passed, 0) and native[4] == interp[4], (native, interp)
            hits, misses = native[2:4]
        else:
            assert native[:3] == interp[:3], (native, interp)
            hits, misses = native[3:]
        # Four calls to the two-instruction RAM routine always fall back.
        assert hits > 0 and misses == (8 if cov == full else 14) + len(omitted) + boot_rtes, native
        print(hits, misses, flush=True)


if __name__ == '__main__':
    for seed in map(int, sys.argv[4:]):
        for system in ('md', 'neogeo'):
            check(sys.argv[1], sys.argv[2], system, Path(sys.argv[3]), seed)
