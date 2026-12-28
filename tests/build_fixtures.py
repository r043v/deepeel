#!/usr/bin/env python3
"""Builds the synthetic GB and Z80 fixtures for the deepeel test suite.

Every fixture is a minimal ROM exercising one exploration behaviour:
  branch     - both sides of a conditional + a ROM->VRAM copy loop
  mbc5       - bank switching through MBC5 registers, cross-bank calls
  dma        - OAM DMA from a ROM source ($FF46)
  irq        - IE/IF set by hand (IRQ forking) + a VBlank handler
  jumptable  - JP HL through a pointer table, both handlers reachable
  calldispatch - inline table behind a plain call to a dispatcher routine
  copytable  - code-pointer table copied ROM->WRAM then indexed there
  rstdispatch - rst $28 jump table inline after the call site
  jtproof    - JP HL through two entries of a table: the proof reaches the others
  dispatch   - indexed JP HL (ld hl,TABLE; add hl,de; ld h,(hl); jp hl): the table's other entries proven code
  loop       - infinite loop, must be contained by the guards
  unreach    - a data blob no code ever touches
  closure    - code left unvisited by a tiny budget, reached by direct flow
  bankdata   - data read through the banked window of an MBC5 cart
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fixtures.gb import build, build_techniques_8bit
from fixtures.md import build_md, build_md_ssf2, build_md_wram, build_md_techniques, build_md_z80
from fixtures.z80 import build_z80_family
from fixtures.ngp import build_ngp
from fixtures.neogeo import build_neogeo_banks
from fixtures.nes_pce import build_nes_pce
from fixtures.movies import build_movies
from fixtures.gba import build_gba
from fixtures.gp32 import build_gp32
from fixtures.dos import build_dos
from fixtures.saturn import build_saturn, build_saturn_cd


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    # the order is kept: later builders may overwrite what earlier ones wrote
    for builder in (build_neogeo_banks, build_md_ssf2, build_md_wram, build_saturn, build_saturn_cd, build_dos, build_gp32, build_gba, build_ngp, build_nes_pce, build_z80_family, build_movies,
                    build_md_z80, build_md_techniques, build_techniques_8bit, build_md, build):
        builder(out)
