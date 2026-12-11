cmake_minimum_required(VERSION 3.16)
project(deepeel VERSION 0.557.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# Link-time optimisation for the whole tree when the toolchain supports it:
# every ordinary target, every embedded runtime and the generated m0boy GB
# machine (via the -flto in BASE_FLAGS below).  The runtimes whose symbols are
# renamed by objcopy after compilation must stay ordinary objects — see the
# *_raw loop at the end of this file (objcopy does not rename inside LTO
# bytecode).  When embedded (m0boy), the host project decides; this tree keeps
# its own choice only when standalone.
include(CheckIPOSupported)
check_ipo_supported(RESULT DP_HAS_LTO LANGUAGES C)
option(DP_LTO "link-time optimisation of the whole tree" ON)
if(DP_HAS_LTO AND DP_LTO)
  set(DP_LTO_FLAG "-flto=auto")
  if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(CMAKE_INTERPROCEDURAL_OPTIMIZATION ON)
  endif()
endif()

find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
  pkg_check_modules(SDL2 QUIET sdl2)
endif()
option(BUILD_GUI "Build the SDL2 live viewer" ON)

# --- the m0boy GB machine (FEMTO8_DIR-style dependency) --------------------
set(M0BOY_DIR "${PROJECT_SOURCE_DIR}/../m0boy" CACHE PATH
    "m0boy repository providing targets/meta/runtime (the GB machine)")
set(DP_GBL_RUNTIME "${M0BOY_DIR}/targets/meta/runtime")
if(NOT EXISTS "${DP_GBL_RUNTIME}/gbl_core.c")
  message(FATAL_ERROR "M0BOY_DIR (${M0BOY_DIR}) must contain targets/meta/runtime/gbl_core.c: \
deepeel embeds m0boy's Game Boy machine instead of its own")
endif()
# m0boy's libraries: the recompiler is linked in, so `deepeel ROM` builds the game
# itself.  Added before this tree's warning options.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT TARGET m0recomp_build)
  set(DEEPEEL_DIR "${PROJECT_SOURCE_DIR}" CACHE PATH "deepeel checkout")
  add_subdirectory("${M0BOY_DIR}" "${CMAKE_BINARY_DIR}/m0boy" EXCLUDE_FROM_ALL)
endif()
add_compile_options(-Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)   # positional Pending/Task literals leave their trailing fields zero on purpose
# --- the m0boy Mega Drive machine (MdFull, 68000 + bus) ----------------------
set(DP_MD_RUNTIME "${M0BOY_DIR}/targets/megadrive/runtime")
set(DP_MD_Z80 "${M0BOY_DIR}/targets/sg1000/runtime")
if(NOT EXISTS "${DP_MD_RUNTIME}/md_full_cpu.c" OR NOT EXISTS "${DP_MD_RUNTIME}/md_trace.h")
  message(FATAL_ERROR "M0BOY_DIR must provide targets/megadrive/runtime with the MD_TRACE hooks")
endif()
# Keep the upstream runtime intact; add a resumable frame entry point to a
# build-tree copy so snapshots taken inside a scanline do not replay events.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${DP_MD_RUNTIME}/md_full_cpu.c")
file(READ "${DP_MD_RUNTIME}/md_full_cpu.c" DP_MD_CPU)
set(DP_MD_FRAME_HEAD "void md_full_frame(MdFull *m, int native) {\n    for (unsigned line = 0; line < FRAME_LINES && !m->fault; ++line) {")
set(DP_MD_FRAME_RESUME "void dp_md_full_frame(MdFull *m, int native, int resume) {\n    unsigned first = resume ? m->line : 0;\n    for (unsigned line = first; line < FRAME_LINES && !m->fault; ++line) {")
string(FIND "${DP_MD_CPU}" "${DP_MD_FRAME_HEAD}" DP_MD_FRAME_POS)
if(DP_MD_FRAME_POS EQUAL -1)
  message(FATAL_ERROR "m0boy MD frame implementation changed; update resumable-frame adaptation")
endif()
string(REPLACE "${DP_MD_FRAME_HEAD}" "${DP_MD_FRAME_RESUME}" DP_MD_CPU "${DP_MD_CPU}")
string(FIND "${DP_MD_CPU}" "if (line == 0) m->irq_pending = !m->no_vint0;" DP_MD_VBLANK_POS)
string(FIND "${DP_MD_CPU}" "    md_frame_wrap(m);" DP_MD_FRAME_END_POS)
if(DP_MD_VBLANK_POS EQUAL -1 OR DP_MD_FRAME_END_POS EQUAL -1)
  message(FATAL_ERROR "m0boy MD frame events changed; update resumable-frame adaptation")
endif()
# a mid-line resume must not replay the line-start work: the Gens DMA model advances its transfer per line (md_full_gens_dma_line)
string(FIND "${DP_MD_CPU}" "if (m->gens_dma && m->gdma_rem) {" DP_MD_GDMA_POS)
if(DP_MD_GDMA_POS EQUAL -1)
  message(FATAL_ERROR "m0boy Gens DMA line step changed; update resumable-frame adaptation")
endif()
string(REPLACE "if (m->gens_dma && m->gdma_rem) {" "if (m->gens_dma && m->gdma_rem && !(resume && line == first)) {" DP_MD_CPU "${DP_MD_CPU}")
string(REPLACE "if (line == 0) m->irq_pending = !m->no_vint0;" "if (line == 0 && !(resume && line == first)) m->irq_pending = !m->no_vint0;" DP_MD_CPU "${DP_MD_CPU}")
# a budget cut ends the call inside the line: the end-of-line work (line hook, render, HINT counter)
# must run once, when the line really finishes, not once per cut
string(FIND "${DP_MD_CPU}" "run_slice(m, md_line_end(m, line), native);" DP_MD_SLICE_POS)
if(DP_MD_SLICE_POS EQUAL -1)
  message(FATAL_ERROR "m0boy MD line loop changed; update the mid-line cut adaptation")
endif()
string(REPLACE "run_slice(m, md_line_end(m, line), native);" "run_slice(m, md_line_end(m, line), native);\n        if (m->fault) break;" DP_MD_CPU "${DP_MD_CPU}")
string(REPLACE "    md_frame_wrap(m);" "    if (m->fault) return;\n    md_frame_wrap(m);" DP_MD_CPU "${DP_MD_CPU}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/dp_md_full_cpu.c" "${DP_MD_CPU}\nvoid md_full_frame(MdFull *m, int native) { dp_md_full_frame(m, native, 0); }\n")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${DP_MD_RUNTIME}/md_full_bus.c")
file(READ "${DP_MD_RUNTIME}/md_full_bus.c" DP_MD_BUS)
set(DP_MD_DMA_READ "uint16_t v = md_full_read16(m, (source++ << 1) & 0xffffffu);")
string(FIND "${DP_MD_BUS}" "${DP_MD_DMA_READ}" DP_MD_DMA_POS)
if(DP_MD_DMA_POS EQUAL -1)
  message(FATAL_ERROR "m0boy MD DMA implementation changed; update DMA observation hook")
endif()
string(REPLACE "${DP_MD_DMA_READ}" "uint32_t dma_addr = (source++ << 1) & 0xffffffu;\n            uint16_t v = md_full_read16(m, dma_addr);\n            if (!m->fault) dp_md_dma_observe(m, dma_addr);" DP_MD_BUS "${DP_MD_BUS}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/dp_md_full_bus.c" "#include \"md_full.h\"\nvoid dp_md_dma_observe(MdFull *, uint32_t);\n${DP_MD_BUS}")
# Z80 sound CPU observation: hooks around its step, its ROM-window reads and
# every sound-bus store (generated copy of md_full_audio.c).
# The generated copy lives in the build directory: bring the headers it includes.
if(EXISTS "${M0BOY_DIR}/targets/common/runtime/m0_divide.h")
  configure_file("${M0BOY_DIR}/targets/common/runtime/m0_divide.h"
    "${CMAKE_CURRENT_BINARY_DIR}/m0_divide.h" COPYONLY)
endif()
file(READ "${DP_MD_RUNTIME}/md_full_audio.c" DP_MD_AUDIO)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${DP_MD_RUNTIME}/md_full_audio.c")
function(dp_md_audio_patch old new)
  string(FIND "${DP_MD_AUDIO}" "${old}" pos)
  if(pos EQUAL -1)
    message(FATAL_ERROR "m0boy MD audio changed; update Z80 observation hooks: ${old}")
  endif()
  string(REPLACE "${old}" "${new}" patched "${DP_MD_AUDIO}")
  set(DP_MD_AUDIO "${patched}" PARENT_SCOPE)
endfunction()
dp_md_audio_patch("at += z80_step(z) * 15u;"
  "dp_md_z80_begin(m, z); { unsigned dp_c = z80_step(z); dp_md_z80_end(m); at += dp_c * 15u; }")
# The fast loop has no per-instruction hook: leave it when someone observes the Z80.
dp_md_audio_patch("if (!traced)\n" "if (!traced && !dp_md_z80_observed(m))\n")
dp_md_audio_patch("if (a < md_rom_size) return md_rom[a];"
  "if (a < md_rom_size) { dp_md_z80_rom_read(m, a); return md_rom[a]; }")
dp_md_audio_patch("static void sound_store(MdFull *m, uint16_t addr, uint8_t value, uint64_t at) {"
  "static void sound_store(MdFull *m, uint16_t addr, uint8_t value, uint64_t at) {\n    dp_md_sound_store(m, addr, value);")
# MdFull::no_audio/no_z80 exist only in MD_PERF builds; drop the bench-only
# short-circuits from the generated copy when upstream uses them unguarded.
string(REPLACE "    if (m->no_audio) return;\n" "" DP_MD_AUDIO "${DP_MD_AUDIO}")
string(REPLACE "    if (m->no_z80) return;\n" "" DP_MD_AUDIO "${DP_MD_AUDIO}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/dp_md_full_audio.c"
  "#include \"md_full.h\"\nvoid dp_md_z80_begin(MdFull *, z80_t *);\nvoid dp_md_z80_end(MdFull *);\nint dp_md_z80_observed(MdFull *);\nvoid dp_md_z80_rom_read(MdFull *, uint32_t);\nvoid dp_md_sound_store(MdFull *, uint16_t, uint8_t);\n${DP_MD_AUDIO}")
add_library(dp_mdmach_lib STATIC
  ${CMAKE_CURRENT_BINARY_DIR}/dp_md_full_cpu.c ${CMAKE_CURRENT_BINARY_DIR}/dp_md_full_bus.c
  ${DP_MD_RUNTIME}/md_full_video.c ${CMAKE_CURRENT_BINARY_DIR}/dp_md_full_audio.c
  ${DP_MD_RUNTIME}/md_ym2612.c ${DP_MD_Z80}/z80.c
  src/mach/mdmach.c src/mach/mdrom.c)
target_compile_definitions(dp_mdmach_lib PRIVATE MD_TRACE MD_THREAD_LOCAL=__thread)
target_include_directories(dp_mdmach_lib PUBLIC src/mach PRIVATE ${DP_MD_RUNTIME} ${DP_MD_Z80})
target_compile_options(dp_mdmach_lib PRIVATE -w)

set(DP_MACHINES "18" CACHE STRING "compiled m0boy machine instances (session workers)")
# CGB-capable runtime also runs DMG cartridges in DMG mode. A DMG-only
# build remains available for small machines or separate regression runs.
set(DP_GBL_CGB 1 CACHE STRING "build the m0boy runtime with Game Boy Color support")
set(DP_GBL_VARIANTS "0:0;1:0;1:0x800;1:0x2000;1:0x8000;2:0x200;3:0;3:0x800;3:0x2000;3:0x8000;3:0x10000;3:0x20000;5:0;5:0x800;5:0x2000;5:0x8000;5:0x10000;5:0x20000"
    CACHE STRING "cartridge shapes compiled into the machine (MBC:ERAM)")

find_program(DP_OBJCOPY objcopy)
find_program(DP_NM nm)
find_program(DP_AR ar)
if(NOT DP_OBJCOPY OR NOT DP_NM OR NOT DP_AR)
  message(FATAL_ERROR "binutils (objcopy, nm, ar) are required to build the machine instances")
endif()

set(GEN ${CMAKE_CURRENT_BINARY_DIR}/gen)
file(MAKE_DIRECTORY ${GEN})

list(LENGTH DP_GBL_VARIANTS nv)
math(EXPR lasti "${DP_MACHINES} - 1")

# ---- generated: counts header, then one instances file with the prefixed
# forwarders, the per-instance data and the api table.
file(WRITE ${GEN}/dp_gbl_counts.h "\
/* generated by CMakeLists.txt: machine variant/instance counts */
#define DP_GBL_VARIANTS ${nv}
#define DP_GBL_MACHINES ${DP_MACHINES}
")

set(g_names "")
set(g_mbc "")
set(g_eram "")
set(g_body "")
set(g_rows "")
set(v 0)
foreach(spec ${DP_GBL_VARIANTS})
  string(REPLACE ":" ";" kv "${spec}")
  list(GET kv 0 mbc)
  list(GET kv 1 eram)
  list(APPEND g_mbc "${mbc}")
  list(APPEND g_eram "${eram}")
  list(APPEND g_names "\"MBC${mbc}/${eram}\"")
  if(mbc EQUAL 0)
    set(rommax 0x8000)
  elseif(mbc EQUAL 1)
    set(rommax 0x200000)
  elseif(mbc EQUAL 2)
    set(rommax 0x40000)
  elseif(mbc EQUAL 3)
    set(rommax 0x400000)
  else()
    set(rommax 0x800000)
  endif()
  string(APPEND g_body "/* variant ${v}: MBC${mbc}, ${eram} bytes of cartridge RAM, ${rommax} of ROM */
")
  foreach(i RANGE ${lasti})
    set(p "v${v}m${i}_")
    if(eram STREQUAL "0")
      set(eram_ref "NULL")
    else()
      set(eram_ref "${p}gbl_eram")
    endif()
    string(APPEND g_body "\
extern uint8_t ${p}gbl_rd(uint16_t a);
extern int32_t ${p}gbl_deepeel_eram_index(uint16_t a);
extern uint8_t ${p}gbl_deepeel_rtc_present, ${p}gbl_deepeel_serial_received;
int ${p}gbl_platform_save_read(uint32_t sector, uint8_t *dst) { (void)sector; (void)dst; return 0; }
int ${p}gbl_platform_save_write(uint32_t sector, const uint8_t *src) { (void)sector; (void)src; return 0; }
extern int ${p}gbl_deepeel_cpu_access(uint16_t a);
void ${p}gbl_coverage_hit(uint16_t bank, uint16_t addr, int entry) { dp_gbl_hook_coverage(${v}, ${i}, bank, addr, entry); }
void ${p}gbl_trace_hook(uint16_t pc) { dp_gbl_hook_trace(${v}, ${i}, pc); }
uint8_t ${p}dp_gbl_rd(uint16_t a) { int allowed = ${p}gbl_deepeel_cpu_access(a); uint8_t val = ${p}gbl_rd(a); if (allowed) val = dp_gbl_hook_read(${v}, ${i}, a, val); return val; }
extern void ${p}gbl_wr(uint16_t a, uint8_t val);
void ${p}dp_gbl_wr(uint16_t a, uint8_t val) { if (${p}gbl_deepeel_cpu_access(a)) dp_gbl_hook_write(${v}, ${i}, a, val); ${p}gbl_wr(a, val); }
void ${p}gbl_deepeel_dma(uint16_t src, uint16_t dst, uint16_t len, unsigned channel) { dp_gbl_hook_dma(${v}, ${i}, src, dst, len, channel); }
uint16_t *${p}gbl_platform_line_begin(uint8_t ly) { return dp_gbl_hook_line_begin(${v}, ${i}, ly); }
void ${p}gbl_platform_line_end(uint8_t ly) { dp_gbl_hook_line_end(${v}, ${i}, ly); }
int ${p}gbl_platform_line_check(uint8_t ly, uint32_t sig) { (void)ly; (void)sig; return 1; }
void ${p}gbl_platform_vblank(void) { dp_gbl_hook_vblank(${v}, ${i}); }
void ${p}gbl_platform_safe_point(void) { dp_gbl_hook_safe(${v}, ${i}); }
/* the ROM lives here; dp_mach_set_rom copies it in (zero-init: .bss, the
 * untouched variants never cost a page) */
const uint8_t ${p}gbl_rom[${rommax}] __attribute__((section(\".bss.gblrom\")));
const gbl_bank_table ${p}gbl_tables[2] = {{0, 0, 0, 0}, {0, 0, 0, 0}};
const uint16_t ${p}gbl_table_count = 2;
extern void ${p}gbl_reset(void);
extern void ${p}gbl_run(void);
extern void ${p}gbl_set_buttons(uint8_t pressed);
extern uint32_t ${p}gbl_state_bytes(void);
extern void ${p}gbl_state_io(void (*io)(void *data, uint32_t bytes, void *ctx), void *ctx, int load);
extern gbl_cpu_t ${p}gbr;
extern uint8_t ${p}gbl_io[0x80];
extern uint8_t ${p}gbl_ie, ${p}gbl_wram[0x2000], ${p}gbl_vram[0x2000], ${p}gbl_oam[0xA0], ${p}gbl_hram[0x80];
extern uint8_t ${p}gbl_joyp, ${p}gbl_interp_only, ${p}gbl_skip_render;
extern uint8_t ${p}gbl_sync_div_skew, ${p}gbl_sync_vba_off_clock;
extern uint32_t ${p}gbl_sync_pad_delay, ${p}gbl_sync_rtc_div;
extern uint16_t ${p}gbl_sync_div_extra;
extern uint16_t ${p}gbl_sync_ppu_phase;
extern void ${p}gbl_ppu_phase_apply(void);
extern uint8_t ${p}gbl_sync_echo_old; extern int16_t ${p}gbl_sync_ly_lag; extern int16_t ${p}gbl_sync_irq_trim; extern int16_t ${p}gbl_sync_halt_snd;
extern void ${p}gbl_echo_apply(void);
extern uint8_t ${p}gbl_eram[];
extern void ${p}gbl_wr(uint16_t a, uint8_t v);
extern const uint8_t *${p}gbl_rmap[16];
extern uint32_t ${p}gbl_frame, ${p}gbl_interp_instrs;
extern uint16_t ${p}gbl_rom0_bank;
extern uint32_t ${p}gbl_rom_banks;
extern uint8_t ${p}gbl_mbc1m;
extern void ${p}gbl_apu_set_rate(uint32_t hz);
extern void ${p}gbl_apu_render(uint8_t *samples, unsigned count);
static const DpGblApi inst_${v}_${i} = {
    ${v}, ${p}gbl_reset, ${p}gbl_run, ${p}gbl_set_buttons, ${p}gbl_state_bytes, ${p}gbl_state_io,
    &${p}gbr, ${p}gbl_io, &${p}gbl_ie, ${p}gbl_wram, ${p}gbl_vram, ${p}gbl_oam, ${p}gbl_hram,
    &${p}gbl_joyp, ${eram_ref}, (const uint8_t *const *)&${p}gbl_rmap, &${p}gbl_frame,
    &${p}gbl_interp_instrs, &${p}gbl_interp_only, &${p}gbl_skip_render,
    (uint8_t *)${p}gbl_rom, ${rommax}, ${p}gbl_wr, ${p}gbl_rd,
    &${p}gbl_sync_div_skew, &${p}gbl_sync_vba_off_clock, &${p}gbl_sync_pad_delay, &${p}gbl_sync_div_extra, &${p}gbl_sync_ppu_phase, ${p}gbl_ppu_phase_apply, &${p}gbl_rom0_bank, &${p}gbl_rom_banks, &${p}gbl_mbc1m,
    &${p}gbl_sync_echo_old, ${p}gbl_echo_apply, &${p}gbl_sync_ly_lag, &${p}gbl_sync_irq_trim, &${p}gbl_sync_halt_snd,
    ${p}gbl_deepeel_eram_index, &${p}gbl_deepeel_rtc_present, &${p}gbl_deepeel_serial_received,
    ${p}gbl_apu_set_rate, ${p}gbl_apu_render, &${p}gbl_sync_rtc_div,
};
")
    string(APPEND g_rows "[${v}][${i}] = &inst_${v}_${i},
")
  endforeach()
  math(EXPR v "${v} + 1")
endforeach()

string(JOIN "," DP_GBL_VARIANTS_COMMA ${DP_GBL_VARIANTS})
string(JOIN ",\n" g_mbc_j ${g_mbc})
string(JOIN ",\n" g_eram_j ${g_eram})
string(JOIN ",\n" g_names_j ${g_names})
file(WRITE ${GEN}/dp_gbl_instances.c "\
/* generated by CMakeLists.txt: prefixed forwarders, data and api table for
 * every (variant, instance) of the m0boy machine. */
#include <stddef.h>
#include \"deepeel/gbl_api.h\"

${g_body}
const DpGblApi *const dp_gbl_inst[DP_GBL_VARIANTS][DP_GBL_MACHINES] = {
${g_rows}};

const uint8_t dp_gbl_variant_mbc[DP_GBL_VARIANTS] = {
${g_mbc_j}};

const uint32_t dp_gbl_variant_eram[DP_GBL_VARIANTS] = {
${g_eram_j}};

const char *dp_gbl_variant_name(int v) {
    static const char *const names[] = {
${g_names_j}};
    return names[v];
}
")

# ---- build-time: compile the runtime per variant, clone instances, archive
set(GBL_ARCH ${GEN}/mach/libgblmach.a)
add_custom_command(OUTPUT ${GBL_ARCH}
  COMMAND ${CMAKE_COMMAND} -E make_directory ${GEN}/mach
  COMMAND ${CMAKE_COMMAND}
    -DDP_GBL_SRC=${DP_GBL_RUNTIME}
    -DDP_GBL_OUT=${GEN}/mach
    -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
    -DOBJCOPY=${DP_OBJCOPY} -DNM=${DP_NM} -DAR=${DP_AR}
    "-DBASE_FLAGS=${CMAKE_C_FLAGS} ${DP_LTO_FLAG}"
    -DDP_GBL_VARIANTS=${DP_GBL_VARIANTS_COMMA}
    -DDP_GBL_CGB=${DP_GBL_CGB}
    -DDP_MACHINES=${DP_MACHINES}
    -DDP_GBL_PATCH=${CMAKE_CURRENT_SOURCE_DIR}/cmake/m0boy-tas-compat.patch
    -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/dp_gbl_build.cmake
  DEPENDS ${DP_GBL_RUNTIME}/gbl_core.c ${DP_GBL_RUNTIME}/gbl_cpu.c
          ${DP_GBL_RUNTIME}/gbl_ppu.c ${DP_GBL_RUNTIME}/gbl_apu.c
          ${DP_GBL_RUNTIME}/gbl.h ${DP_GBL_RUNTIME}/gbl_internal.h
          ${DP_GBL_RUNTIME}/gbl_options.h
          cmake/dp_gbl_build.cmake cmake/m0boy-tas-compat.patch cmake/m0boy-lcd-anchor.patch
  COMMENT "Building the m0boy GB machine (${nv} variants x ${DP_MACHINES} instances)")
add_custom_target(dp_gblmach DEPENDS ${GBL_ARCH})
add_library(dp_gblmach_lib STATIC IMPORTED GLOBAL)
set_target_properties(dp_gblmach_lib PROPERTIES IMPORTED_LOCATION ${GBL_ARCH})
add_dependencies(dp_gblmach_lib dp_gblmach)

# --- core library: everything but main(); the gui file follows SDL2 availability
set(DP_GUI_LIBS "")
if(SDL2_FOUND AND BUILD_GUI)
  set(DP_GUI_LIBS ${SDL2_LIBRARIES})
endif()

# the version the reports and the .map.png metadata carry
add_compile_definitions(DEEPEEL_VERSION="${PROJECT_VERSION}")

add_library(deepeel_core STATIC
  src/core/cart.c
  src/core/cart_md.c
  src/platform/md/md_registry.c
  src/explore/md_trace.c
  src/cpu/m68k/m68k_disasm.c
  src/platform/md/movie.c
  src/core/snapshot_png.c
  src/core/zip.c
  src/core/gbs.c
  src/core/music_index.c
  src/core/music_index_seeds.c
  src/core/rip_verify.c
  src/core/bk2.c
  src/core/bizhawk.c
  src/core/desync.c
  src/core/desync_explain.c
  src/core/desync_log.c
  src/core/desync_hash.c
  src/core/domain_map.c
  src/core/desync_hw.c
  src/core/desync_spins.c
  src/core/platforms.c
  src/core/emuprofile.c
  src/core/desync_trace.c
  src/core/dsy_reader.c
  src/core/desync_watch.c
  src/core/desync_src.c
  src/core/refpipe.c
  src/core/zfile.c
  src/core/dppng.c
  src/core/dpmasks.c
  src/core/screencmp.c
  src/core/desync_tracecmp.c
  src/core/desync_ng_events.c
  src/core/dpjson.c
  src/core/dputil.c
  src/core/desync_run.c
  src/core/desync_ref.c
  src/core/sha256.c
  src/core/sha1.c
  src/core/md5.c
  src/core/statefile.c
  src/core/sta.c
  src/platform/gb/gb_registry.c
  src/cpu/sm83/sm83_disasm.c
  src/cpu/sm83/sm83_isa.c
  src/mach/gb_machine.c
  src/mach/m0boy.c
  src/mach/lr_cmd.c
  src/mach/bh_cmd.c
  ${GEN}/dp_gbl_instances.c
  src/explore/results.c
  src/explore/flightrec.c
  src/explore/core.c
  src/explore/core_config.c
  src/explore/core_spool.c src/explore/core_threads.c src/explore/core_report.c src/explore/core_closure.c src/explore/core_screen.c src/explore/core_dsy.c src/explore/core_observe.c src/explore/core_sites.c src/explore/core_workers.c
  src/explore/auto.c
  src/explore/stack.c
  src/explore/xpose.c
  src/explore/core_map.c
  src/explore/core_gbseeds.c
  src/explore/frontier.c
  src/explore/ramarch.c
  src/explore/stop.c
  src/explore/gambatte_init.c
  src/explore/tas.c
  src/report/report.c
  src/report/map.c
  src/report/heat.c
  src/gui/font5x7.c
  src/gui/canvas.c
  src/gui/livewin.c
  src/gui/liveview.c
  src/explore/tasshot.c
  src/gui/fbwatch.c
  src/gui/windows.c
)
find_package(Threads REQUIRED)
find_library(LZ4_LIB lz4 REQUIRED) # fast state compression for the exploration spool
find_package(ZLIB REQUIRED) # PNG maps and snapshots: compressed image and zTXt chunks
target_link_libraries(deepeel_core PUBLIC Threads::Threads ZLIB::ZLIB ${LZ4_LIB} m dp_gblmach_lib dp_mdmach_lib deepeel_libretro ${CMAKE_DL_LIBS})
target_link_libraries(dp_mdmach_lib PUBLIC deepeel_core)   # the V-int diagnostic writer uses the shared DSY writer
target_compile_definitions(deepeel_core PRIVATE DP_GBL_COLOR_BUILD=$<BOOL:${DP_GBL_CGB}>)
target_compile_definitions(deepeel_core PRIVATE DP_FIRMWARE_DIR="${M0BOY_DIR}/roms")
target_include_directories(deepeel_core PUBLIC
  src include ${GEN} ${DP_GBL_RUNTIME} ${SDL2_INCLUDE_DIRS})
if(SDL2_FOUND AND BUILD_GUI)
  set(DP_HAS_GUI 1)
  add_compile_definitions(DP_HAS_GUI=1)
endif()

add_library(deepeel_lib STATIC src/deepeel.c src/core/dpmovie.c src/platform/snes/movie.c src/core/tasfetch.c src/core/tasdb.c src/core/gbsfetch.c src/core/compat.c)   # libdeepeel.a: deepeel_main() (include/deepeel.h)
target_compile_definitions(deepeel_lib PRIVATE DP_GBL_COLOR_BUILD=$<BOOL:${DP_GBL_CGB}>)
target_compile_definitions(deepeel_lib PRIVATE DP_FIRMWARE_DIR="${M0BOY_DIR}/roms")
target_include_directories(deepeel_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
set_target_properties(deepeel_lib PROPERTIES OUTPUT_NAME deepeel POSITION_INDEPENDENT_CODE ON)
add_executable(deepeel src/deepeel_cli.c)
target_compile_definitions(deepeel_core PRIVATE DP_DESYNC_TOOLS="${CMAKE_CURRENT_SOURCE_DIR}/tools")
target_link_libraries(deepeel PRIVATE deepeel_lib m0recomp_build)
target_link_libraries(deepeel_lib PUBLIC ZLIB::ZLIB)
add_library(deepeel_libretro STATIC src/mach/libretro.c src/mach/lr_machine.c)
target_include_directories(deepeel_libretro PUBLIC src)
target_link_libraries(deepeel PRIVATE deepeel_libretro ${CMAKE_DL_LIBS})

add_executable(lr_dsy EXCLUDE_FROM_ALL tools/lr_dsy.c)
target_link_libraries(lr_dsy PRIVATE deepeel_core)

add_library(deepeel_z80 STATIC
  ${M0BOY_DIR}/targets/sg1000/runtime/z80.c
  src/cpu/z80/z80.c
  src/cpu/z80/z80_isa.c
  src/mach/sega_machine.c
  src/mach/md_machine.c
  src/cpu/z80/provenance.c
  src/cpu/z80/command.c
  src/platform/sega/sega.c)
target_include_directories(deepeel_z80 PUBLIC
  ${M0BOY_DIR}/targets/sg1000/runtime src)
add_library(deepeel_sg STATIC
  ${M0BOY_DIR}/targets/sg1000/runtime/sg1000.c
  ${M0BOY_DIR}/targets/sg1000/runtime/sg_audio.c
  ${M0BOY_DIR}/targets/sg1000/runtime/tms9918.c
  src/platform/sega/backend_sg.c)
target_compile_definitions(deepeel_sg PRIVATE
  machine=dp_sg_machine sg_stack_limit=dp_sg_stack_limit
  sg_sync=dp_sg_sync sg_event=dp_sg_event sg_halt=dp_sg_halt
  sg_exec=dp_sg_exec sg_interp_block=dp_sg_interp_block sg_step=dp_sg_step)
target_include_directories(deepeel_sg PRIVATE ${M0BOY_DIR}/targets/common/runtime)
target_link_libraries(deepeel_sg PUBLIC deepeel_z80)
set(DP_GG_VDP_SOURCE ${GEN}/dp_gg_vdp.c)
add_custom_command(OUTPUT ${DP_GG_VDP_SOURCE}
  COMMAND ${CMAKE_COMMAND} -DINPUT=${M0BOY_DIR}/targets/gamegear/runtime/gg_vdp.c
    -DOUTPUT=${DP_GG_VDP_SOURCE} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/dp_gg_instrument.cmake
  DEPENDS ${M0BOY_DIR}/targets/gamegear/runtime/gg_vdp.c cmake/dp_gg_instrument.cmake VERBATIM)
add_library(deepeel_gg STATIC
  ${M0BOY_DIR}/targets/gamegear/runtime/gg.c
  ${DP_GG_VDP_SOURCE}
  ${M0BOY_DIR}/targets/gamegear/runtime/gg_psg.c
  src/platform/sega/backend_gg.c)
target_include_directories(deepeel_gg PRIVATE
  ${M0BOY_DIR}/targets/gamegear/runtime ${M0BOY_DIR}/targets/common/runtime)
target_compile_definitions(deepeel_gg PRIVATE GG_ROM_TRACE=1)
target_link_libraries(deepeel_gg PUBLIC deepeel_z80)
# A separate MSX1 instance: shared Z80 CPU, distinct SG/TMS/AY runtime symbols.
set(DP_MSX_SOURCE ${GEN}/dp_msx_runtime.c)
add_custom_command(OUTPUT ${DP_MSX_SOURCE}
  COMMAND ${CMAKE_COMMAND}
    -DINPUT=${M0BOY_DIR}/targets/msx/runtime/msx.c -DOUTPUT=${DP_MSX_SOURCE}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/dp_msx_instrument.cmake
  DEPENDS ${M0BOY_DIR}/targets/msx/runtime/msx.c cmake/dp_msx_instrument.cmake
  VERBATIM)
add_library(deepeel_msx_raw STATIC
  ${M0BOY_DIR}/targets/sg1000/runtime/sg1000.c
  ${M0BOY_DIR}/targets/sg1000/runtime/tms9918.c
  ${DP_MSX_SOURCE}
  ${M0BOY_DIR}/targets/msx/runtime/msx_ay.c
  src/platform/msx/backend.c src/platform/msx/registry.c)
target_compile_definitions(deepeel_msx_raw PRIVATE SG_MSX=1 SG_MSX_RAM=65536)
target_include_directories(deepeel_msx_raw PRIVATE
  ${M0BOY_DIR}/targets/sg1000/runtime ${M0BOY_DIR}/targets/common/runtime
  ${M0BOY_DIR}/targets/msx/runtime ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/msx)
set(DP_MSX_ARCHIVE ${CMAKE_CURRENT_BINARY_DIR}/libdeepeel_msx.a)
add_custom_command(OUTPUT ${DP_MSX_ARCHIVE}
  BYPRODUCTS ${DP_MSX_ARCHIVE}.syms
  COMMAND ${CMAKE_COMMAND} -DNM=${DP_NM} -DOBJCOPY=${DP_OBJCOPY}
    -DINPUT=$<TARGET_FILE:deepeel_msx_raw> -DOUTPUT=${DP_MSX_ARCHIVE}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/dp_msx_prefix.cmake
  DEPENDS deepeel_msx_raw cmake/dp_msx_prefix.cmake VERBATIM)
add_custom_target(dp_msx_runtime DEPENDS ${DP_MSX_ARCHIVE})
add_library(deepeel_msx STATIC IMPORTED GLOBAL)
set_target_properties(deepeel_msx PROPERTIES IMPORTED_LOCATION ${DP_MSX_ARCHIVE}
  INTERFACE_LINK_LIBRARIES deepeel_z80)
add_dependencies(deepeel_msx dp_msx_runtime)
target_link_libraries(deepeel_lib PUBLIC deepeel_msx)
add_library(deepeel_sega STATIC src/platform/sega/command.c src/platform/sega/closure.c src/platform/sega/tas.c src/core/bizhawk.c src/platform/sega/registry.c src/explore/frontier.c src/core/bk2.c src/core/md5.c src/core/zip.c src/core/sha1.c src/core/statefile.c src/gui/fbwatch.c src/explore/ramarch.c src/explore/flightrec.c src/explore/core.c src/explore/core_config.c src/explore/core_spool.c src/explore/core_threads.c src/explore/core_report.c src/explore/core_closure.c src/explore/core_screen.c src/explore/core_dsy.c src/explore/core_observe.c src/explore/core_sites.c src/explore/core_workers.c)
target_link_libraries(deepeel_sega PUBLIC deepeel_core)
target_link_libraries(deepeel_sega PUBLIC ZLIB::ZLIB)
# Native 256-wide Master System instance of the GG runtime (GG_OUT_WIDTH=256,
# the PC Master System panel: no GG window crop, no filter — gg.h) — the
# fidelity bench plays the SMS profile on the console's own screen. Same
# namespacing technique: every global prefixed dp_sms_, backend getter renamed.
add_library(deepeel_sms_raw STATIC
  ${M0BOY_DIR}/targets/gamegear/runtime/gg.c
  ${DP_GG_VDP_SOURCE}
  ${M0BOY_DIR}/targets/gamegear/runtime/gg_psg.c
  src/platform/sega/backend_gg.c)
target_compile_definitions(deepeel_sms_raw PRIVATE GG_ROM_TRACE=1 GG_OUT_WIDTH=256 dp_sega_backend_gg=dp_sega_backend_sms)
target_include_directories(deepeel_sms_raw PRIVATE
  ${M0BOY_DIR}/targets/gamegear/runtime ${M0BOY_DIR}/targets/common/runtime
  ${M0BOY_DIR}/targets/sg1000/runtime)
# dp_embed_runtime(NAME RAW ARCHIVE PREFIX PATTERNS [ALL])
# Prefixes every matching global of the raw runtime object library with objcopy (the MSX/Sega
# technique) into ARCHIVE, and adds the custom target dp_<NAME>_runtime that produces it.
function(dp_embed_runtime NAME RAW ARCHIVE PREFIX PATTERNS)
  add_custom_command(OUTPUT ${ARCHIVE}
    BYPRODUCTS ${ARCHIVE}.syms
    COMMAND ${CMAKE_COMMAND} -DNM=${DP_NM} -DOBJCOPY=${DP_OBJCOPY}
      -DINPUT=$<TARGET_FILE:${RAW}> -DOUTPUT=${ARCHIVE}
      "-DPREFIX=${PREFIX}" "-DPATTERNS=${PATTERNS}"
      -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/dp_prefix_symbols.cmake
    DEPENDS ${RAW} cmake/dp_prefix_symbols.cmake VERBATIM)
  if(ARGV5 STREQUAL "ALL")
    add_custom_target(dp_${NAME}_runtime ALL DEPENDS ${ARCHIVE})
  else()
    add_custom_target(dp_${NAME}_runtime DEPENDS ${ARCHIVE})
  endif()
endfunction()

set(DP_SMS_ARCHIVE ${CMAKE_CURRENT_BINARY_DIR}/libdeepeel_sms.a)
dp_embed_runtime(sms deepeel_sms_raw ${DP_SMS_ARCHIVE} dp_sms_ "machine|gg[A-Za-z0-9_]*|sg[A-Za-z0-9_]*|tms[A-Za-z0-9_]*" ALL)
add_library(deepeel_sms STATIC IMPORTED GLOBAL)
set_target_properties(deepeel_sms PROPERTIES IMPORTED_LOCATION ${DP_SMS_ARCHIVE}
  INTERFACE_LINK_LIBRARIES deepeel_z80)
add_dependencies(deepeel_sms dp_sms_runtime)
target_link_libraries(deepeel_sega PUBLIC deepeel_sms)

# Thread-local flavour of each Sega-family runtime (kernel workers): the same sources compiled
# with M0_TL=__thread, so one backend instance serves any number of worker threads, each with its
# own machine.  The globals are namespaced (dp_<id>t_) so they never meet the plain runtimes.
function(dp_sega_tls_flavour ID PREFIX PATTERNS)
  set(RAW deepeel_${ID}t_raw)
  set(ARCH ${CMAKE_CURRENT_BINARY_DIR}/libdeepeel_${ID}t.a)
  add_library(${RAW} STATIC ${ARGN})
  target_compile_definitions(${RAW} PRIVATE M0_TL=__thread M0_NO_INPUT_PROBE ${DP_TLS_DEFS_${ID}})
  target_include_directories(${RAW} PRIVATE ${DP_TLS_INCS_${ID}})
  add_custom_command(OUTPUT ${ARCH}
    BYPRODUCTS ${ARCH}.syms
    COMMAND ${CMAKE_COMMAND} -DNM=${DP_NM} -DOBJCOPY=${DP_OBJCOPY}
      -DINPUT=$<TARGET_FILE:${RAW}> -DOUTPUT=${ARCH}
      "-DPREFIX=${PREFIX}" "-DPATTERNS=${PATTERNS}"
      -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/dp_prefix_symbols.cmake
    DEPENDS ${RAW} cmake/dp_prefix_symbols.cmake VERBATIM)
  add_library(deepeel_${ID}t STATIC IMPORTED GLOBAL)
  set_target_properties(deepeel_${ID}t PROPERTIES IMPORTED_LOCATION ${ARCH} INTERFACE_LINK_LIBRARIES deepeel_z80)
  add_custom_target(dp_${ID}t_runtime DEPENDS ${ARCH})
  add_dependencies(deepeel_${ID}t dp_${ID}t_runtime)
  target_link_libraries(deepeel_sega PUBLIC deepeel_${ID}t)
endfunction()
set(DP_TLS_DEFS_gg GG_ROM_TRACE=1 dp_sega_backend_gg=dp_sega_backend_ggt)
set(DP_TLS_INCS_gg ${M0BOY_DIR}/targets/gamegear/runtime ${M0BOY_DIR}/targets/common/runtime ${M0BOY_DIR}/targets/sg1000/runtime)
dp_sega_tls_flavour(gg dp_ggt_ "machine|sg[A-Za-z0-9_]*|gg[A-Za-z0-9_]*|tms[A-Za-z0-9_]*"
  ${M0BOY_DIR}/targets/gamegear/runtime/gg.c ${DP_GG_VDP_SOURCE} ${M0BOY_DIR}/targets/gamegear/runtime/gg_psg.c src/platform/sega/backend_gg.c)
# 256-column Master System flavour of the GG runtime for the live watch (the Game Gear flavour box-filters to 160)
set(DP_TLS_DEFS_sms GG_ROM_TRACE=1 GG_OUT_WIDTH=256 dp_sega_backend_gg=dp_sega_backend_smst)
set(DP_TLS_INCS_sms ${M0BOY_DIR}/targets/gamegear/runtime ${M0BOY_DIR}/targets/common/runtime ${M0BOY_DIR}/targets/sg1000/runtime)
dp_sega_tls_flavour(sms dp_smst_ "machine|sg[A-Za-z0-9_]*|gg[A-Za-z0-9_]*|tms[A-Za-z0-9_]*"
  ${M0BOY_DIR}/targets/gamegear/runtime/gg.c ${DP_GG_VDP_SOURCE} ${M0BOY_DIR}/targets/gamegear/runtime/gg_psg.c src/platform/sega/backend_gg.c)
set(DP_TLS_DEFS_sg dp_sega_backend_sg=dp_sega_backend_sgt)
set(DP_TLS_INCS_sg ${M0BOY_DIR}/targets/common/runtime ${M0BOY_DIR}/targets/sg1000/runtime)
dp_sega_tls_flavour(sg dp_sgt_ "machine|sg[A-Za-z0-9_]*|tms[A-Za-z0-9_]*"
  ${M0BOY_DIR}/targets/sg1000/runtime/sg1000.c ${M0BOY_DIR}/targets/sg1000/runtime/sg_audio.c ${M0BOY_DIR}/targets/sg1000/runtime/tms9918.c src/platform/sega/backend_sg.c)
set(DP_TLS_DEFS_msx SG_MSX=1 SG_MSX_RAM=65536 dp_msx_backend=dp_msx_backendt)
set(DP_TLS_INCS_msx ${M0BOY_DIR}/targets/sg1000/runtime ${M0BOY_DIR}/targets/common/runtime ${M0BOY_DIR}/targets/msx/runtime ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/msx)
dp_sega_tls_flavour(msx dp_msxt_ "machine|sg_[A-Za-z0-9_]*|sg1000_[A-Za-z0-9_]*|tms[A-Za-z0-9_]*|msx_[A-Za-z0-9_]*|dp_msx_(info|observe|bios_[a-z_]*|init|close|cpu|read|write|in|out|advance|rom_index|ram_index|state_size|save|load|buttons|return)"
  ${M0BOY_DIR}/targets/sg1000/runtime/sg1000.c ${M0BOY_DIR}/targets/sg1000/runtime/tms9918.c ${DP_MSX_SOURCE} ${M0BOY_DIR}/targets/msx/runtime/msx_ay.c src/platform/msx/backend.c)
target_link_libraries(deepeel_sega PUBLIC deepeel_sg deepeel_gg deepeel_msx deepeel_sms deepeel_z80 Threads::Threads)
target_link_libraries(deepeel_lib PUBLIC deepeel_sega)
# --- the m0boy NES machine (6502 + PPU + APU runtime) ------------------------
# The runtime's globals (`machine`, nes_*/apu_*/ppu_*) are namespaced with
# objcopy — the MSX/Sega technique — so they cannot collide with the other
# embedded runtimes (the GG runtime exports its own `machine`).
set(DP_NES_RUNTIME "${M0BOY_DIR}/targets/nes/runtime")
if(NOT EXISTS "${DP_NES_RUNTIME}/nes_trace.h" OR NOT EXISTS "${DP_NES_RUNTIME}/6502.c")
  message(FATAL_ERROR "M0BOY_DIR must provide targets/nes/runtime with the NES_TRACE hooks")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${DP_NES_RUNTIME}/6502.c" "${DP_NES_RUNTIME}/nes.c")
file(READ "${DP_NES_RUNTIME}/6502.c" DP_NES_CPU)
file(READ "${DP_NES_RUNTIME}/nes.c" DP_NES_NES)
if(NOT DP_NES_CPU MATCHES "if \\(nes_trace\\.stop\\)")
  message(FATAL_ERROR "m0boy NES core lost the trace stop point; update deepeel's machine bridge")
endif()
if(NOT DP_NES_NES MATCHES "nes_frame_rest")
  message(FATAL_ERROR "m0boy NES frame lost the resumable entry point; update deepeel's machine bridge")
endif()
add_library(deepeel_nes_raw STATIC
  src/cpu/m6502/m6502.c
  src/cpu/m6502/m6502_isa.c
  src/mach/nesmach.c
  src/mach/nes_machine.c
  src/platform/nes/registry.c
  src/platform/nes/tas.c
  ${DP_NES_RUNTIME}/6502.c
  ${DP_NES_RUNTIME}/nes.c
  ${DP_NES_RUNTIME}/apu.c
  ${DP_NES_RUNTIME}/ppu.c)
target_compile_definitions(deepeel_nes_raw PRIVATE NES_TRACE NES_PPU_REFERENCE M0_TL=__thread M0_NO_INPUT_PROBE)
target_include_directories(deepeel_nes_raw PUBLIC src
  ${DP_NES_RUNTIME} "${M0BOY_DIR}/targets/common/runtime")
set(DP_NES_ARCHIVE ${CMAKE_CURRENT_BINARY_DIR}/libdeepeel_nes.a)
dp_embed_runtime(nes deepeel_nes_raw ${DP_NES_ARCHIVE} dp_nesrt_ "machine|nes_[A-Za-z0-9_]*|apu_[A-Za-z0-9_]*|ppu_[A-Za-z0-9_]*")
add_library(deepeel_nes STATIC IMPORTED GLOBAL)
set_target_properties(deepeel_nes PROPERTIES IMPORTED_LOCATION ${DP_NES_ARCHIVE})
add_dependencies(deepeel_nes dp_nes_runtime)
target_link_libraries(deepeel_lib PUBLIC deepeel_z80 deepeel_nes deepeel_core)
set(DP_PCE_RUNTIME "${M0BOY_DIR}/targets/pce/runtime")
add_library(deepeel_pce_runtime STATIC
  src/mach/pcemach.c
  ${DP_PCE_RUNTIME}/huc6280.c
  ${DP_PCE_RUNTIME}/vdc.c
  ${DP_PCE_RUNTIME}/psg.c)
target_include_directories(deepeel_pce_runtime PUBLIC src ${DP_PCE_RUNTIME}
  "${M0BOY_DIR}/targets/common/runtime"
  PRIVATE include)
target_compile_definitions(deepeel_pce_runtime PRIVATE PCE_TRACE M0_TL=__thread M0_NO_INPUT_PROBE)
add_library(deepeel_pce STATIC
  src/platform/pce/hucdec.c
  src/mach/pce_machine.c
  src/mach/huc_isa.c
  src/mach/m68k_isa.c
  src/platform/pce/registry.c
  src/platform/pce/tas.c)
target_compile_definitions(deepeel_pce PRIVATE PCE_TRACE M0_TL=__thread M0_NO_INPUT_PROBE)
target_link_libraries(deepeel_pce PUBLIC deepeel_core deepeel_pce_runtime)
target_link_libraries(deepeel_lib PUBLIC deepeel_pce)

# --- the m0boy Neo Geo Pocket machine (TLCS-900H + K2GE + T6W28) -------------
# The runtime is compiled with the trace hooks on (NGP_TRACE) and a
# thread-local machine global (M0_TL), then the whole archive is prefixed
# dp_ngp_ so the names cannot meet the other embedded runtimes (the GG one
# exports its own `machine`, and the sound Z80 shares the SG-1000 core).
set(DP_NGP_RUNTIME "${M0BOY_DIR}/targets/ngp/runtime")
if(NOT EXISTS "${DP_NGP_RUNTIME}/ngp.c" OR NOT EXISTS "${DP_NGP_RUNTIME}/ngp_trace.h")
  message(FATAL_ERROR "M0BOY_DIR must provide targets/ngp/runtime with the NGP_TRACE hooks")
endif()
set(DP_NGP_ARCHIVE ${CMAKE_CURRENT_BINARY_DIR}/libdeepeel_ngp.a)
add_library(deepeel_ngp_raw STATIC
  src/cpu/tlcs900/tlcs900.c
  src/mach/ngp_isa.c
  src/mach/ngp_machine.c
  src/mach/ngpmach.c
  src/platform/ngp/registry.c
  ${DP_NGP_RUNTIME}/ngp.c
  ${DP_NGP_RUNTIME}/ngp_cpu.c
  ${DP_NGP_RUNTIME}/ngp_gfx.c
  ${DP_NGP_RUNTIME}/ngp_psg.c
  ${DP_NGP_RUNTIME}/ngp_z80.c
  ${DP_NGP_RUNTIME}/ngp_bios.c
  ${DP_MD_Z80}/z80.c)
target_compile_definitions(deepeel_ngp_raw PRIVATE NGP_TRACE M0_TL=__thread)
target_include_directories(deepeel_ngp_raw PUBLIC src
  ${DP_NGP_RUNTIME} ${DP_MD_Z80} "${M0BOY_DIR}/targets/common/runtime")
target_link_libraries(deepeel_ngp_raw PUBLIC deepeel_core)
dp_embed_runtime(ngp deepeel_ngp_raw ${DP_NGP_ARCHIVE} dp_ngp_ "machine|ngp_[A-Za-z0-9_]*|z80_[A-Za-z0-9_]*")
add_library(deepeel_ngp STATIC IMPORTED GLOBAL)
set_target_properties(deepeel_ngp PROPERTIES IMPORTED_LOCATION ${DP_NGP_ARCHIVE})
add_dependencies(deepeel_ngp dp_ngp_runtime)
target_link_libraries(deepeel_lib PUBLIC deepeel_ngp)

# --- the m0boy WonderSwan machine (V30MZ + SoC) ------------------------------
# No trace-compile switch is needed: the runtime exposes the observation
# points as function-pointer sinks (instruction/memory read/memory write)
# that the bridge installs per observer.  The archive is prefixed dp_ws_ so
# the runtime's ws_* symbols cannot meet anything else; the bridge's own
# dp_ws_* entry points are not matched by the prefix patterns (anchored).
set(DP_WS_RUNTIME "${M0BOY_DIR}/targets/wonderswan/runtime")
if(NOT EXISTS "${DP_WS_RUNTIME}/ws.c" OR NOT EXISTS "${DP_WS_RUNTIME}/ws_cpu.c")
  message(FATAL_ERROR "M0BOY_DIR must provide targets/wonderswan/runtime (ws.c, ws_cpu.c)")
endif()
set(DP_DOS_RUNTIME "${M0BOY_DIR}/targets/dos/runtime")
set(DP_WS_ARCHIVE ${CMAKE_CURRENT_BINARY_DIR}/libdeepeel_ws.a)
add_library(deepeel_ws_raw STATIC
  src/cpu/v30mz/v30mz.c
  src/mach/dos_machine.c
  ${DP_DOS_RUNTIME}/dos_le.c
  ${DP_DOS_RUNTIME}/dos_x86.c
  ${DP_DOS_RUNTIME}/dos_services.c
  ${DP_DOS_RUNTIME}/dos_stk.c
  ${DP_DOS_RUNTIME}/dos_assets.c
  src/mach/ws_isa.c
  src/mach/ws_machine.c
  src/mach/wsmach.c
  src/platform/ws/registry.c
  ${DP_WS_RUNTIME}/ws.c
  ${DP_WS_RUNTIME}/ws_cpu.c
  ${DP_WS_RUNTIME}/ws_video.c
  ${DP_WS_RUNTIME}/ws_eeprom.c
  ${DP_WS_RUNTIME}/ws_uart.c
  ${DP_WS_RUNTIME}/ws_audio.c
  ${DP_WS_RUNTIME}/ws_rtc.c
  ${DP_WS_RUNTIME}/ws_flash.c)
target_compile_definitions(deepeel_ws_raw PRIVATE WS_ENABLE_BIZHAWK_TIMING=1 WS_ENABLE_COLOR=1)
target_include_directories(deepeel_ws_raw PUBLIC src
  ${DP_WS_RUNTIME} ${DP_DOS_RUNTIME} "${M0BOY_DIR}/targets/wonderswan/host")
target_link_libraries(deepeel_ws_raw PUBLIC deepeel_core)
dp_embed_runtime(ws deepeel_ws_raw ${DP_WS_ARCHIVE} dp_ws_ "ws_[A-Za-z0-9_]*")
add_library(deepeel_ws STATIC IMPORTED GLOBAL)
set_target_properties(deepeel_ws PROPERTIES IMPORTED_LOCATION ${DP_WS_ARCHIVE})
add_dependencies(deepeel_ws dp_ws_runtime)
target_link_libraries(deepeel_lib PUBLIC deepeel_ws)

# --- the m0boy GP32 machine (S3C2400 / ARM920T) ------------------------------
# The runtime is a plain re-entrant library (every symbol carries its own
# prefix): compiled as it is, with link time optimisation when available.
set(DP_GP32_RUNTIME "${M0BOY_DIR}/targets/gp32/runtime")
if(NOT EXISTS "${DP_GP32_RUNTIME}/s3c2400.c" OR NOT EXISTS "${DP_GP32_RUNTIME}/gp32_host.c")
  message(FATAL_ERROR "M0BOY_DIR must provide targets/gp32/runtime (s3c2400.c, gp32_host.c)")
endif()
add_library(deepeel_gp32 STATIC
  src/mach/arm_isa.c
  src/mach/gp32_machine.c
  src/platform/gp32/pages.c
  src/platform/gp32/registry.c
  ${DP_GP32_RUNTIME}/s3c2400_bus.c
  ${DP_GP32_RUNTIME}/arm920t.c
  ${DP_GP32_RUNTIME}/s3c2400.c
  ${DP_GP32_RUNTIME}/gp32_smc.c
  ${DP_GP32_RUNTIME}/gp32_exec.c
  ${DP_GP32_RUNTIME}/gp32_hle.c
  ${DP_GP32_RUNTIME}/gp32_host.c
  ${DP_GP32_RUNTIME}/gp32_state.c
  ${DP_GP32_RUNTIME}/gp32_shot.c)
target_compile_definitions(deepeel_gp32 PRIVATE GP32_SYNC_CARD="${DP_GP32_RUNTIME}/../sync_card.py")
target_include_directories(deepeel_gp32 PUBLIC src ${DP_GP32_RUNTIME})
target_link_libraries(deepeel_gp32 PUBLIC deepeel_core ZLIB::ZLIB m)
# DP_HAS_LTO is checked at the top of the file; this target follows the tree's
# global choice (off when embedded, see above).
# Not when embedded: the host project links this archive with its own toolchain,
# which may not read link time optimisation objects (Clang without a plugin).
if(DP_HAS_LTO AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set_target_properties(deepeel_gp32 PROPERTIES INTERPROCEDURAL_OPTIMIZATION ON)
endif()
target_link_libraries(deepeel_lib PUBLIC deepeel_gp32)

# Neo Geo runs the shared 68000 and Z80 implementations in both applications.
if(NOT TARGET m0boy_neogeo_runtime)
  add_subdirectory("${M0BOY_DIR}/targets/neogeo/runtime" "${CMAKE_CURRENT_BINARY_DIR}/m0boy-neogeo")
  target_link_libraries(m0boy_neogeo_runtime PUBLIC deepeel_z80)
endif()
target_sources(deepeel_lib PRIVATE src/mach/neogeo_machine.c src/mach/neogeo_dsy.c src/mach/neogeo_profile.c)
target_link_libraries(deepeel_lib PUBLIC m0boy_neogeo_rom)

# Saturn shares m0boy's runtime. The optional movie build patches a private copy.
option(DP_SATURNUS_TAS_COMPAT "Use experimental Saturnus VRAM timing for TAS replay" OFF)
if(DP_SATURNUS_TAS_COMPAT AND TARGET m0boy_saturn_runtime)
  message(FATAL_ERROR "DP_SATURNUS_TAS_COMPAT requires a deepeel-owned Saturn runtime target")
endif()
if(NOT TARGET m0boy_saturn_runtime)
  set(dp_saturn_runtime "${M0BOY_DIR}/targets/saturn/runtime")
  if(DP_SATURNUS_TAS_COMPAT)
    set(dp_saturn_copy "${CMAKE_CURRENT_BINARY_DIR}/saturnus-tas-runtime")
    set(dp_saturn_patch "${CMAKE_CURRENT_SOURCE_DIR}/cmake/m0boy-saturnus-tas-compat.patch")
    file(GLOB dp_saturn_sources CONFIGURE_DEPENDS
      "${dp_saturn_runtime}/*.c" "${dp_saturn_runtime}/*.h" "${dp_saturn_runtime}/CMakeLists.txt")
    foreach(dp_saturn_source IN LISTS dp_saturn_sources)
      get_filename_component(dp_saturn_name "${dp_saturn_source}" NAME)
      configure_file("${dp_saturn_source}" "${dp_saturn_copy}/${dp_saturn_name}" COPYONLY)
    endforeach()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${dp_saturn_patch}")
    execute_process(COMMAND patch --batch --forward -p1 -i "${dp_saturn_patch}"
      WORKING_DIRECTORY "${dp_saturn_copy}" RESULT_VARIABLE dp_saturn_patch_result)
    if(NOT dp_saturn_patch_result EQUAL 0)
      message(FATAL_ERROR "Saturnus TAS compatibility patch failed for ${dp_saturn_runtime}")
    endif()
    set(dp_saturn_runtime "${dp_saturn_copy}")
    set(SATURN_NEIGHBOR_TARGETS "${M0BOY_DIR}/targets")
  endif()
  add_subdirectory("${dp_saturn_runtime}" "${CMAKE_CURRENT_BINARY_DIR}/m0boy-saturn")
endif()
target_sources(deepeel_lib PRIVATE
  src/mach/saturn_machine.c
  src/mach/sh2_isa.c
  src/platform/saturn/registry.c
  src/platform/saturn/bios_hle.c)
target_link_libraries(deepeel_lib PUBLIC m0boy_saturn_runtime)

option(BUILD_SATURN_VULKAN "Build the Saturn Vulkan shaders when the Vulkan SDK is available" ON)
if(BUILD_SATURN_VULKAN)
  find_package(Vulkan QUIET)
  find_program(DP_GLSLANG_VALIDATOR glslangValidator)
  if(Vulkan_FOUND AND DP_GLSLANG_VALIDATOR)
    foreach(vdp vdp1 vdp2 capture)
      set(shader "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/saturn/shaders/${vdp}.comp")
      set(header "${CMAKE_CURRENT_BINARY_DIR}/saturn_${vdp}_spirv.h")
      add_custom_command(OUTPUT "${header}"
        COMMAND "${DP_GLSLANG_VALIDATOR}" -V --target-env vulkan1.0 --vn dp_saturn_${vdp}_spirv
                -o "${header}" "${shader}"
        DEPENDS "${shader}" VERBATIM)
      list(APPEND DP_SATURN_SHADER_HEADERS "${header}")
    endforeach()
    add_custom_target(deepeel_saturn_shaders DEPENDS ${DP_SATURN_SHADER_HEADERS})
    add_library(deepeel_saturn_vulkan STATIC src/platform/saturn/vulkan_video.c)
    add_dependencies(deepeel_saturn_vulkan deepeel_saturn_shaders)
    target_include_directories(deepeel_saturn_vulkan PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
    target_link_libraries(deepeel_saturn_vulkan PUBLIC m0boy_saturn_runtime Vulkan::Vulkan)
    if(SDL2_FOUND AND BUILD_GUI)
      target_sources(deepeel_saturn_vulkan PRIVATE src/platform/saturn/vulkan_present.c)
      target_include_directories(deepeel_saturn_vulkan PRIVATE ${SDL2_INCLUDE_DIRS})
      target_compile_definitions(deepeel_saturn_vulkan PRIVATE DP_SATURN_VULKAN_PRESENT)
      target_link_libraries(deepeel_saturn_vulkan PUBLIC ${SDL2_LIBRARIES})
    endif()
    target_link_libraries(deepeel_lib PUBLIC deepeel_saturn_vulkan)
    target_compile_definitions(deepeel_lib PRIVATE DP_HAS_SATURN_VULKAN)
  endif()
endif()

target_link_libraries(deepeel_lib PUBLIC deepeel_core m ${DP_GUI_LIBS})

option(BUILD_TESTS "Build the test suite" ON)
if(BUILD_TESTS AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)   # not when embedded (m0boy links libdeepeel)
  enable_testing()
  add_subdirectory(tests)
endif()

if(SDL2_FOUND AND BUILD_GUI)
  message(STATUS "SDL2 ${SDL2_VERSION}: gui enabled")
else()
  message(STATUS "SDL2 not found: gui disabled")
endif()

# Link-time optimisation (cmake/pgo.cmake): the platform runtimes whose symbols are renamed by objcopy after
# compilation must stay ordinary objects (objcopy does not rename inside LTO bytecode)
get_property(dp_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
foreach(t IN LISTS dp_targets)
  if(t MATCHES "_raw$")
    # real objects only: the objcopy prefixing of these archives needs a symbol
    # table, and IPO (own choice above or inherited from a host project) would
    # emit LTO bytecode
    set_target_properties(${t} PROPERTIES INTERPROCEDURAL_OPTIMIZATION FALSE)
    target_compile_options(${t} PRIVATE -fno-lto)
  endif()
endforeach()

# SNES uses the common campaign, coverage kernel and live window.
set(DP_SNES_RUNTIME "${M0BOY_DIR}/targets/snes/runtime")
if(EXISTS "${DP_SNES_RUNTIME}/snes_sa1.c")
  add_library(deepeel_snes STATIC src/mach/snes_machine.c
    "${DP_SNES_RUNTIME}/snes.c" "${DP_SNES_RUNTIME}/snes_cpu.c"
    "${DP_SNES_RUNTIME}/snes_ppu.c" "${DP_SNES_RUNTIME}/snes_smp.c"
    "${DP_SNES_RUNTIME}/snes_dsp.c" "${DP_SNES_RUNTIME}/snes_dsp1.c"
    "${DP_SNES_RUNTIME}/snes_fx.c" "${DP_SNES_RUNTIME}/snes_sa1.c")
  target_compile_definitions(deepeel_snes PRIVATE SNES_TRACE machine=dp_snes_runtime_machine)
  target_include_directories(deepeel_snes PRIVATE "${DP_SNES_RUNTIME}" "${M0BOY_DIR}/targets/common/runtime")
  target_compile_definitions(deepeel_lib PRIVATE DP_HAS_SNES)
  target_link_libraries(deepeel_lib PUBLIC deepeel_snes)
endif()

# DSY1 producers for the m0boy NES and PCE runtimes (the candidate side of `deepeel desync`), built straight from the
# m0boy sources; the bridge-level ones (pce_bridge_dsy) need the full platform library and stay manual.
foreach(dsy_target nes pce)
  set(dsy_runtime "${M0BOY_DIR}/targets/${dsy_target}/runtime")
  if(dsy_target STREQUAL "nes")
    set(dsy_src ${dsy_runtime}/nes.c ${dsy_runtime}/6502.c ${dsy_runtime}/apu.c ${dsy_runtime}/ppu.c)
  else()
    set(dsy_src ${dsy_runtime}/pce.c ${dsy_runtime}/huc6280.c ${dsy_runtime}/vdc.c ${dsy_runtime}/psg.c)
  endif()
  if(EXISTS "${dsy_runtime}" AND EXISTS "${PROJECT_SOURCE_DIR}/tools/${dsy_target}_dsy.c")
    add_executable(${dsy_target}_dsy EXCLUDE_FROM_ALL tools/${dsy_target}_dsy.c ${dsy_src})
    target_compile_definitions(${dsy_target}_dsy PRIVATE M0_NO_INPUT_PROBE M0_TL=)
    target_include_directories(${dsy_target}_dsy PRIVATE ${dsy_runtime} "${M0BOY_DIR}/targets/common/runtime")
    target_link_libraries(${dsy_target}_dsy PRIVATE m)
  endif()
endforeach()
if(SDL2_FOUND)
  add_executable(lr_play EXCLUDE_FROM_ALL tools/lr_play.c)
  target_include_directories(lr_play PRIVATE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(lr_play PRIVATE deepeel_core ${SDL2_LIBRARIES})
endif()
