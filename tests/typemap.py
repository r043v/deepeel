#!/usr/bin/env python3
"""typemap: typed contents name registers and bit fields in the event comparator (platform table) and in a declared log header."""
import os, subprocess, sys, tempfile
exe, out = sys.argv[1], sys.argv[2]
d = tempfile.mkdtemp(dir=out)
def ev(path, header, v):
    open(path, 'w').write(header + '#kind regw a=addr b=width v=value class=io,reg level=info\n'
        'ev f=1 t=10 x=0 k=regw pc=06004000 a=25f80000 b=00000002 v=00008000\n'
        'ev f=1 t=20 x=0 k=regw pc=06004002 a=25fe00a0 b=00000004 v=%08x\n' % v)
a, b = os.path.join(d, 'a.ev'), os.path.join(d, 'b.ev')
ev(a, '#evlog v1 platform=saturn\n', 0xffff); ev(b, '#evlog v1 platform=saturn\n', 0xfffe)
r = subprocess.run([exe, 'desync', 'evdiff', a, b], capture_output=True, text=True).stdout
assert '[scu.IMS]' in r and '[vdp2reg.TVMD]' in r, r
# a log that declares its own types (no platform table): a repeated record
decl = ('#evlog v1 platform=-\n#base\tdev\t0x1000\n#type\tcmd\t4\n#f\tOP\t0\t2\t0\t4\tinfo\n#at\tdev\t0x0\tCMD\tcmd\t8\t4\tcfg\n')
ev(a, decl, 1); ev(b, decl, 2)
open(a, 'a').write('ev f=2 t=30 x=0 k=regw pc=0 a=1000000c b=2 v=1\n'); open(b, 'a').write('ev f=2 t=30 x=0 k=regw pc=0 a=1000000c b=2 v=2\n')
r = subprocess.run([exe, 'desync', 'evdiff', a, b], capture_output=True, text=True).stdout
assert 'differ' in r or 'CONTENT' in r, r
print('typemap ok')
