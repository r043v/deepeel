# Variables d’environnement

Table des variables lues par le code (`getenv`), générée depuis `src/` le 2026-12-03 : 110 variables.
La colonne « Rôle » reprend le commentaire du code quand il existe ; « — » signale une variable à documenter.
Aucune de ces variables n’est requise pour un usage normal : ce sont des réglages de mesure et de débogage.

| Variable | Rôle (commentaire du code) | Fichiers |
|---|---|---|
| `DEEPEEL_AUTO_KEEP` | test control: the forks keep their coverage files | `explore/auto.c` |
| `DEEPEEL_COMPAT_DIR` | — | `core/emuprofile.c` |
| `DEEPEEL_DEBUG_CGB_HRAM` | — | `mach/gb_machine.c` |
| `DEEPEEL_DEBUG_CGB_WRAM` | — | `mach/gb_machine.c` |
| `DEEPEEL_DEBUG_WATCHR` | desync diagnostics | `mach/m0boy.c` |
| `DEEPEEL_DEBUG_WATCHW` | desync diagnostics | `mach/m0boy.c` |
| `DEEPEEL_DEBUG_WATCHWR` | "lo-hi" hex range, desync diagnostics | `mach/m0boy.c` |
| `DEEPEEL_DIVERGE_FRAMES` | — | `explore/core.c` |
| `DEEPEEL_DIVERGE_PCT` | — | `explore/core.c` |
| `DEEPEEL_DIVERGE_TOL` | — | `explore/core.c` |
| `DEEPEEL_DSY_BOUNDARY_FORCE` | — | `core/desync_run.c` |
| `DEEPEEL_DSY_DIGEST` | — | `mach/gb_machine.c` |
| `DEEPEEL_DSY_DIRECT` | — | `explore/core.c` |
| `DEEPEEL_DSY_FRAMES` | — | `core/timing_trace.h`, `explore/core.c` |
| `DEEPEEL_DSY_FROM` | — | `core/timing_trace.h`, `explore/core.c` |
| `DEEPEEL_DSY_SNES_BOUNDARY` | — | `deepeel.c` |
| `DEEPEEL_DSY_STRIDE` | — | `deepeel.c`, `explore/core.c` |
| `DEEPEEL_DSY_TIMING_TRACE` | set by `desync run --timing-trace`: the core's instruction trace | `core/desync_ref.c`, `core/desync_src.c`, `core/timing_trace.h` … |
| `DEEPEEL_DSY_TIMING_WATCH` | --timing-watch: the bus writes as well | `core/desync_ref.c`, `core/desync_src.c`, `explore/core.c` … |
| `DEEPEEL_DSY_TIMING_WATCH_ONLY` | — | `core/desync_ref.c`, `mach/snes_machine.c` |
| `DEEPEEL_FCEUX` | — | `core/desync_run.c`, `core/desync_src.c` |
| `DEEPEEL_FCEUX_LUA` | — | `core/desync_src.c` |
| `DEEPEEL_FCEUX_NEWPPU` | — | `core/desync_src.c` |
| `DEEPEEL_FLIGHT_DIR` | — | `deepeel.c`, `explore/auto.c`, `explore/core.c` |
| `DEEPEEL_FLIGHT_DISK_EVERY` | — | `explore/core.c` |
| `DEEPEEL_FLIGHT_MB` | — | `explore/auto.c`, `explore/core.c` |
| `DEEPEEL_FLIGHT_RAM_EVERY` | — | `explore/core.c` |
| `DEEPEEL_GBS_MATCH` | — | `deepeel.c` |
| `DEEPEEL_GB_PATH_STEPS` | short paths, many entries: Zelda 39 M steps 4x the natural bytes of 100000-step paths | `deepeel.c` |
| `DEEPEEL_GB_POINTER_SEEDS` | — | `deepeel.c` |
| `DEEPEEL_HISTORY_DUMP_MAX` | — | `mach/snes_machine.c` |
| `DEEPEEL_HISTORY_EVENTS` | — | `mach/snes_machine.c` |
| `DEEPEEL_KDUMP` | — | `mach/m0boy.c` |
| `DEEPEEL_KWRAM` | <n>:<file>: WRAM at vblank n | `mach/m0boy.c` |
| `DEEPEEL_LIVE_DUMP` | control output: what the window shows, once a second | `explore/auto.c`, `gui/livewin.c` |
| `DEEPEEL_LOCAL_FREE_CAP_GB` | test control: pretend the local disk has at most N GiB free | `explore/auto.c` |
| `DEEPEEL_MAPWIN_DUMP` | test hook: the last drawn map as a binary PPM | `gui/windows.c` |
| `DEEPEEL_MD_OWN_NAME` | — | `gui/windows.c` |
| `DEEPEEL_MIDX_DEBUG` | every hit with its tier, position and game key | `core/music_index_seeds.c` |
| `DEEPEEL_NATIVE_LOAD_STATE` | — | `core/desync_ref.c` |
| `DEEPEEL_NATIVE_SAVE_STATES` | — | `core/desync_ref.c` |
| `DEEPEEL_NATIVE_STATE_DIR` | — | `core/desync_ref.c` |
| `DEEPEEL_NO_SEGA_CLOSURE` | C3 option B: the provenance closure inside the kernel | `platform/sega/command.c` |
| `DEEPEEL_NO_WINDOW` | — | `explore/auto.c` |
| `DEEPEEL_PCE_REF_CORE` | — | `platform/pce/tas.c` |
| `DEEPEEL_REF_WAIT_S` | — | `gui/fbwatch.c` |
| `DEEPEEL_SCREEN_EVERY` | — | `core/screencmp.c` |
| `DEEPEEL_SCREEN_OUT` | — | `core/screencmp.c`, `explore/core.c` |
| `DEEPEEL_SCREEN_PCT` | — | `core/desync_run.c` |
| `DEEPEEL_SCREEN_REMAP` | 0: compare the RGB values themselves | `core/screencmp.c` |
| `DEEPEEL_SCREEN_TOL` | — | `core/desync_run.c` |
| `DEEPEEL_STOP_ON_DIVERGE` | — | `explore/core.c` |
| `DEEPEEL_TASDB` | the same root as the tasdb module | `core/desync_run.c`, `core/tasdb.c`, `explore/auto.c` |
| `DEEPEEL_TAS_CGB_BIOS` | — | `deepeel.c` |
| `DEEPEEL_TAS_DIVEXTRA` | — | `mach/gb_machine.c` |
| `DEEPEEL_TAS_DIVSKEW` | — | `mach/gb_machine.c` |
| `DEEPEEL_TAS_HALTSND` | — | `mach/gb_machine.c` |
| `DEEPEEL_TAS_HRAM` | — | `explore/core.c` |
| `DEEPEEL_TAS_INSTR` | — | `mach/m0boy.c` |
| `DEEPEEL_TAS_INSTR_IF` | — | `mach/m0boy.c` |
| `DEEPEEL_TAS_INSTR_WIN` | — | `mach/m0boy.c` |
| `DEEPEEL_TAS_IRQTRIM` | — | `mach/gb_machine.c` |
| `DEEPEEL_TAS_LYLAG` | — | `mach/gb_machine.c` |
| `DEEPEEL_TAS_MASKS` | the movie as tools/lr_dsy masks (U D L R B A Select Start), for the reference side | `deepeel.c` |
| `DEEPEEL_TAS_NOECHO` | — | `mach/gb_machine.c` |
| `DEEPEEL_TAS_NOINIT` | — | `mach/gb_machine.c` |
| `DEEPEEL_TAS_NOMODE3` | — | `mach/gb_machine.c` |
| `DEEPEEL_TAS_OFFCLOCK` | — | `mach/gb_machine.c` |
| `DEEPEEL_TAS_PADDELAY` | — | `mach/gb_machine.c` |
| `DEEPEEL_TAS_PPUPHASE` | — | `mach/gb_machine.c` |
| `DEEPEEL_TAS_RTCOFF` | — | `mach/gb_machine.c` |
| `DEEPEEL_TAS_SNES_COMPAT` | — | `deepeel.c` |
| `DEEPEEL_TAS_WRAM` | — | `explore/core.c` |
| `DEEPEEL_TAS_WRAM_BASE` | — | `explore/core.c` |
| `DEEPEEL_WATCH_REF` | — | `explore/ref_feed.h` |
| `DP_LR_PAD_DEVICE` | force the port-1 controller type (e.g. 0x101 = GPGX "MD Joypad 3 Button", 0x201 = 6 Button) | `mach/libretro.c` |
| `DP_MD_DSY_FROM` | DP_MD_DSY_STRIDE=N: write every N-th V-int only (long movies) | `mach/mdmach.c` |
| `DP_MD_DSY_STRIDE` | — | `mach/mdmach.c` |
| `DP_MD_DSY_TO` | — | `mach/mdmach.c` |
| `DP_MD_DSY_VINT` | — | `mach/mdmach.c` |
| `DP_MD_DSY_ZRAM` | DP_MD_DSY_ZRAM=1: add the 8 KiB Z80 RAM block "zram" (Z80 handshake debugging) | `mach/mdmach.c` |
| `DP_MD_GENS` | — | `mach/mdmach.c` |
| `DP_MD_LINESCREEN` | — | `mach/mdmach.c` |
| `DP_MD_PAD_LINE0` | — | `mach/mdmach.c` |
| `DP_MD_PCLOG` | diagnostic: instruction PCs in V-int window a:b, optional pc range lo:hi | `mach/mdmach.c` |
| `DP_MD_PCLOG_V` | diagnostic: instruction PCs in V-int window a:b, optional pc range lo:hi | `mach/mdmach.c` |
| `DP_MD_SHOT` | — | `mach/mdmach.c` |
| `DP_MD_SHOT_FRAMES` | — | `mach/mdmach.c` |
| `DP_MD_SHOT_FROM` | — | `mach/mdmach.c` |
| `DP_MD_SHOT_STEP` | — | `mach/mdmach.c` |
| `DP_MD_SHOT_TO` | — | `mach/mdmach.c` |
| `DP_MD_VINT_LOG` | — | `mach/mdmach.c` |
| `DP_MD_WLOG` | — | `mach/mdmach.c` |
| `DP_MD_WLOG_V` | — | `mach/mdmach.c` |
| `DP_NES_EDGE_CYC` | — | `mach/nesmach.c` |
| `DP_NES_FRAME_EDGE` | — | `mach/nesmach.c` |
| `DP_NES_RAM_FILL` | — | `mach/nesmach.c` |
| `DP_NES_WARMUP` | — | `mach/nesmach.c` |
| `DP_NO_VSEED` | wide-address vector tables (68000): every handler is a forced start, queued after the natural path so they run first (cheap, and starved oth | `explore/core.c` |
| `DP_PAD_DEBUG` | — | `mach/pce_machine.c` |
| `DP_PCE_INTERP` | — | `mach/pcemach.c` |
| `DP_SATURN_TRACE` | — | `mach/saturn_machine.c` |
| `DP_SEGA_TAS_MASKS` | — | `platform/sega/tas.c` |
| `DP_TAS_PAD_SHIFT` | — | `explore/core.c` |
| `DP_WATCH_EVLOG` | — | `gui/watch.c` |
| `DP_WATCH_FPS` | — | `core/desync_run.c`, `core/desync_watch.c`, `gui/fbwatch.c` |
| `DP_WATCH_JITTER` | per window present: how many frames the tile advanced (smooth = steady), once a second | `gui/windows.c` |
| `DP_WATCH_LEAN` | — | `explore/core.c` |
| `DP_WATCH_SMOOTH` | — | `gui/fbwatch.c` |
| `DP_WS_EDGE_LINES` | — | `mach/wsmach.c` |
