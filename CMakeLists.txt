cmake_minimum_required(VERSION 3.16)
project(deepeel VERSION 0.632.0 LANGUAGES C CXX)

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

if(WIN32)   # the mingw build: POSIX shims, on the include path of this build alone (the Linux build is untouched)
  set(DEEPEEL_WIN_PREFIX "" CACHE PATH "prefix holding the cross-built lz4 and libarchive (include/, lib/)")
  if(DEEPEEL_WIN_PREFIX)
    list(PREPEND CMAKE_FIND_ROOT_PATH "${DEEPEEL_WIN_PREFIX}")
    list(PREPEND CMAKE_PREFIX_PATH "${DEEPEEL_WIN_PREFIX}")
  endif()
  include_directories(BEFORE ${PROJECT_SOURCE_DIR}/src/compat)
  set(CMAKE_FIND_LIBRARY_SUFFIXES ".a")
  add_compile_definitions(LIBARCHIVE_STATIC)
  add_compile_options($<$<COMPILE_LANGUAGE:C>:-include${PROJECT_SOURCE_DIR}/src/compat/posix_win.h>)
endif()
if(WIN32)   # mingw: the cross SDL2, statically (its headers and libraries, not the host's); a console program, SDL's main stays out of the way
  set(SDL2_FOUND TRUE)
  find_path(SDL2_INCLUDE_DIRS SDL.h PATH_SUFFIXES SDL2 REQUIRED)
  find_library(DP_SDL2_STATIC NAMES libSDL2.a REQUIRED)
  set(SDL2_LIBRARIES ${DP_SDL2_STATIC} -lm -ldinput8 -ldxguid -ldxerr8 -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 -lshell32 -lsetupapi -lversion -luuid -lcfgmgr32 -lrpcrt4 -lws2_32)
  add_compile_definitions(SDL_MAIN_HANDLED)
  add_link_options(-static)   # no DLL next to the exe: libgcc, winpthread and the rest are inside
else()
  find_package(PkgConfig QUIET)
  if(PkgConfig_FOUND)
    pkg_check_modules(SDL2 QUIET sdl2)
  endif()
endif()
option(BUILD_GUI "Build the SDL2 live viewer" ON)
# The windows' Vulkan renderer (SDL's: no SDK needed), independent of the GBA and Saturn compositors.
option(BUILD_WINDOW_VULKAN "Let the deepeel windows use the Vulkan renderer" ON)
if(NOT BUILD_WINDOW_VULKAN)
  add_compile_definitions(DP_NO_WINDOW_VULKAN)
endif()

# --- the m0boy GB machine (optional dependency) --------------------
set(M0BOY_DIR "${PROJECT_SOURCE_DIR}/../m0boy" CACHE PATH
    "m0boy repository providing targets/meta/runtime (the GB machine)")
set(DP_GBL_RUNTIME "${M0BOY_DIR}/targets/meta/runtime")
if(NOT EXISTS "${DP_GBL_RUNTIME}/gbl_core.c")
  message(FATAL_ERROR "M0BOY_DIR (${M0BOY_DIR}) must contain targets/meta/runtime/gbl_core.c: \
deepeel embeds m0boy's Game Boy machine instead of its own")
endif()
# --- desync: the DSY4 capture format, the comparator and its decoders ------
set(DESYNC_DIR "${PROJECT_SOURCE_DIR}/desync" CACHE PATH "desync tree (libdsy4, libdesync, the desync subcommands)")
if(NOT EXISTS "${DESYNC_DIR}/include/dsy4/writer.h")
  message(FATAL_ERROR "DESYNC_DIR (${DESYNC_DIR}) must contain include/dsy4/writer.h")
endif()
include_directories(${DESYNC_DIR}/include)
# m0boy's libraries: the recompiler is linked in, so `deepeel ROM` builds the game
# itself.  Added before this tree's warning options.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Movie compatibility: the default keeps the hardware timings in m0boy (the real SH-2
# pipeline costs, the shared bus and the cache).  A movie was timed against one emulator,
# so a build may select that emulator's timing instead: the SH-2 per-operation cycles and,
# for Saturnus, its VRAM bus patch.  This is a compile-time choice, never the default.
set(DP_SAT_COMPAT "none" CACHE STRING "Saturn movie-compatibility timing: none, saturnus, ymir, yabause")
set_property(CACHE DP_SAT_COMPAT PROPERTY STRINGS none saturnus ymir yabause)
if(DP_SATURNUS_TAS_COMPAT AND DP_SAT_COMPAT STREQUAL "none")
  # the old boolean option keeps its meaning, and the cache says which profile is built
  set(DP_SAT_COMPAT "saturnus" CACHE STRING "Saturn movie-compatibility timing: none, saturnus, ymir, yabause" FORCE)
endif()
if(NOT DP_SAT_COMPAT STREQUAL "none")
  if(NOT DP_SAT_COMPAT MATCHES "^(saturnus|ymir|yabause)$")
    message(FATAL_ERROR "DP_SAT_COMPAT must be none, saturnus, ymir or yabause (got '${DP_SAT_COMPAT}')")
  endif()
  if(TARGET m0boy_saturn_runtime)
    message(FATAL_ERROR "DP_SAT_COMPAT requires a deepeel-owned Saturn runtime target")
  endif()
  if(DP_SAT_COMPAT STREQUAL "saturnus")
    # Saturnus also needs its VRAM write latencies, carried by the patch on a private copy.
    set(dp_saturn_runtime "${M0BOY_DIR}/targets/saturn/runtime")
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
    set(SATURN_NEIGHBOR_TARGETS "${M0BOY_DIR}/targets")
    set(SAT_COMPAT_PROFILE 1)
    add_subdirectory("${dp_saturn_copy}" "${CMAKE_CURRENT_BINARY_DIR}/m0boy-saturn")
  elseif(DP_SAT_COMPAT STREQUAL "ymir")
    set(SAT_COMPAT_PROFILE 2)   # Ymir's per-operation costs; no source patch
  else()
    set(SAT_COMPAT_PROFILE 3)   # Yabause's per-operation costs; no source patch
  endif()
endif()
if(NOT TARGET m0recomp_build)
  set(DEEPEEL_DIR "${PROJECT_SOURCE_DIR}" CACHE PATH "deepeel checkout")
  add_subdirectory("${M0BOY_DIR}" "${CMAKE_BINARY_DIR}/m0boy" EXCLUDE_FROM_ALL)
endif()
include("${M0BOY_DIR}/cmake/machines.cmake")   # m0boy_machine(): the consoles, declared by m0boy
add_compile_options(-Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)   # positional Pending/Task literals leave their trailing fields zero on purpose
# --- the m0boy Mega Drive machine (MdFull, 68000 + bus) ----------------------
add_library(dp_mdmach_lib STATIC src/mach/mdmach.c src/mach/mdrom.c)
m0boy_machine(dp_mdmach_lib megadrive TRACE)
target_compile_definitions(dp_mdmach_lib PRIVATE MD_VDP_STATUS_FILTER=dp_md_tas_status MD_VDP_FIFO_BYPASS=dp_md_tas_fifo_bypass MD_VDP_FIFO_LEAD=dp_md_tas_fifo_lead MD_ZRAM_WRITE=dp_md_tas_zram_write)
target_include_directories(dp_mdmach_lib PUBLIC src/mach)
target_compile_options(dp_mdmach_lib PRIVATE -w)

set(DP_MACHINES "18" CACHE STRING "compiled m0boy machine instances (session workers)")
# CGB-capable runtime also runs DMG cartridges in DMG mode. A DMG-only
# build remains available for small machines or separate regression runs.
set(DP_GBL_CGB 1 CACHE STRING "build the m0boy runtime with Game Boy Color support")
include(${M0BOY_DIR}/cmake/gb_variants.cmake)
set(DP_GBL_VARIANTS "${M0BOY_GB_SHAPES}"
    CACHE STRING "cartridge shapes compiled into the machine (MBC:ERAM)")

set(DP_OBJCOPY "${CMAKE_OBJCOPY}")
set(DP_NM "${CMAKE_NM}")
set(DP_AR "${CMAKE_AR}")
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
  elseif(mbc EQUAL 6)
    set(rommax 0x100000) # HuC1: six bank bits; more would push .bss past 2 GiB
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
#ifdef _WIN32   /* PE gives a named section, and a const array, file space: a plain zero-initialised array stays .bss */
uint8_t ${p}gbl_rom[${rommax}];
#else
const uint8_t ${p}gbl_rom[${rommax}] __attribute__((section(\".bss.gblrom\")));
#endif
const gbl_bank_table ${p}gbl_tables[2] = {{0, 0, 0, 0}, {0, 0, 0, 0}};
const uint16_t ${p}gbl_table_count = 2;
extern void ${p}gbl_reset(void);
extern void ${p}gbl_power_on(void);
extern void ${p}gbl_skip_boot(void);
extern int ${p}gbl_boot_hle(int variant, const GblBootInput *in, GblBootInfo *out);
extern const char *${p}gbl_boot_hle_reason(int variant);
extern void ${p}gbl_run(void);
extern void ${p}gbl_set_buttons(uint8_t pressed);
extern uint32_t ${p}gbl_state_bytes(void);
extern void ${p}gbl_state_io(void (*io)(void *data, uint32_t bytes, void *ctx), void *ctx, int load);
extern void ${p}gbl_state_describe(gbl_field_fn fn, void *ctx);
extern gbl_cpu_t ${p}gbr;
extern uint8_t ${p}gbl_io[0x80];
extern uint8_t ${p}gbl_ie, ${p}gbl_wram[0x2000], ${p}gbl_vram[0x2000], ${p}gbl_oam[0xA0], ${p}gbl_hram[0x80];
extern uint8_t ${p}gbl_joyp, ${p}gbl_interp_only, ${p}gbl_skip_render, ${p}gbl_cgb;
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
extern uint32_t ${p}gbl_bizstate_load(const uint8_t *st, uint32_t n);
static const DpGblApi inst_${v}_${i} = {
    ${v}, ${p}gbl_reset, ${p}gbl_power_on, ${p}gbl_skip_boot, ${p}gbl_run, ${p}gbl_set_buttons, ${p}gbl_boot_hle, ${p}gbl_boot_hle_reason, ${p}gbl_state_bytes, ${p}gbl_state_io, ${p}gbl_state_describe,
    &${p}gbr, ${p}gbl_io, &${p}gbl_ie, ${p}gbl_wram, ${p}gbl_vram, ${p}gbl_oam, ${p}gbl_hram,
    &${p}gbl_joyp, ${eram_ref}, (const uint8_t *const *)&${p}gbl_rmap, &${p}gbl_frame,
    &${p}gbl_interp_instrs, &${p}gbl_interp_only, &${p}gbl_skip_render, &${p}gbl_cgb,
    (uint8_t *)${p}gbl_rom, ${rommax}, ${p}gbl_wr, ${p}gbl_rd,
    &${p}gbl_sync_div_skew, &${p}gbl_sync_vba_off_clock, &${p}gbl_sync_pad_delay, &${p}gbl_sync_div_extra, &${p}gbl_sync_ppu_phase, ${p}gbl_ppu_phase_apply, &${p}gbl_rom0_bank, &${p}gbl_rom_banks, &${p}gbl_mbc1m,
    &${p}gbl_sync_echo_old, ${p}gbl_echo_apply, &${p}gbl_sync_ly_lag, &${p}gbl_sync_irq_trim, &${p}gbl_sync_halt_snd,
    ${p}gbl_deepeel_eram_index, &${p}gbl_deepeel_rtc_present, &${p}gbl_deepeel_serial_received,
    ${p}gbl_apu_set_rate, ${p}gbl_apu_render, &${p}gbl_sync_rtc_div,
    ${p}gbl_bizstate_load,
};
")
    string(APPEND g_rows "[${v}][${i}] = &inst_${v}_${i},
")
  endforeach()
  math(EXPR v "${v} + 1")
endforeach()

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

# ---- build-time: m0boy compiles its runtime per variant and clones the instances;
# the patch is deepeel's movie-sync knobs (gbl_sync_*: the recording emulators' quirks)
m0boy_gb_variants(dp_gblmach_lib
  OUT ${GEN}/mach
  VARIANTS ${DP_GBL_VARIANTS}
  INSTANCES ${DP_MACHINES}
  CGB ${DP_GBL_CGB}
  FLAGS "${CMAKE_C_FLAGS} ${DP_LTO_FLAG}"
  DEFINES GBL_COVERAGE GBL_TRACE GBL_VRAM_HOOK=1 GBL_ACCESS_BLOCK=1 GBL_DEEPEEL_DMA_HOOK=1 GBL_BOOT_HLE_TRACE_HOST=1
  CPU_DEFINES gbl_rd=dp_gbl_rd gbl_wr=dp_gbl_wr
  HOOK_PREFIX dp_gbl_
  PATCH ${CMAKE_CURRENT_SOURCE_DIR}/cmake/m0boy-tas-compat.patch)

# --- core library: everything but main(); the gui file follows SDL2 availability
set(DP_GUI_LIBS "")
if(SDL2_FOUND AND BUILD_GUI)
  set(DP_GUI_LIBS ${SDL2_LIBRARIES})
endif()

# the version the reports and the .map.png metadata carry
add_compile_definitions(DEEPEEL_VERSION="${PROJECT_VERSION}")

# One file per console under src/profiles: tooling row, exploration settings, hardware map.  No dependency.
add_library(deepeel_profiles STATIC src/core/platforms.c
  src/profiles/gb.c
  src/profiles/snes.c
  src/profiles/nes.c
  src/profiles/pce.c
  src/profiles/md.c
  src/profiles/ngp.c
  src/profiles/neogeo.c
  src/profiles/saturn.c
  src/profiles/dos.c
  src/profiles/ws.c
  src/profiles/vectrex.c
  src/profiles/m0plus.c
  src/profiles/gp32.c
  src/profiles/gba.c
  src/profiles/sega8.c
  src/profiles/msx.c
  src/profiles/vectrex.c
  src/profiles/m0plus.c)
target_link_libraries(deepeel_profiles PRIVATE m0boy_saturn_runtime)  # saturn_physical
target_include_directories(deepeel_profiles PUBLIC src PRIVATE
  ${M0BOY_DIR}/targets/sg1000/runtime ${M0BOY_DIR}/targets/saturn/runtime)   # headers only (z80.h, saturn.h)

add_subdirectory(${DESYNC_DIR} desync EXCLUDE_FROM_ALL)
add_library(deepeel_core STATIC
  src/core/cart.c
  src/core/cart_md.c
  src/platform/md/trace.c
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
  src/core/emuprofile.c
  src/core/dsy_capture.c
  src/core/desync_watch.c
  src/core/desync_src.c
  src/core/desync_cygne.c
  src/core/zfile.c
  src/core/dppng.c
  src/core/dpmasks.c
  src/core/dputil.c
  src/core/desync_run.c
  src/core/desync_gbboot.c
  src/core/desync_ref.c
  src/core/sha256.c
  src/core/sha1.c
  src/core/md5.c
  src/core/statefile.c
  src/core/dirty.c src/core/keep.c
  src/core/sta.c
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
  src/explore/cli.c
  src/explore/core_spool.c src/explore/core_threads.c src/explore/core_report.c src/explore/core_closure.c src/explore/core_screen.c src/explore/core_dsy.c src/explore/core_observe.c src/explore/core_sites.c src/explore/core_forced.c src/explore/core_profiles.c src/explore/core_workers.c
  src/explore/auto.c
  src/explore/view_grid.c
  src/explore/camp_view.c
  src/explore/scout_sig.c
  src/explore/camp_trace.c
  src/explore/camp_script.c
  src/explore/profile_set.c
  src/explore/stack.c
  src/explore/origin.c
  src/explore/xpose.c
  src/explore/core_map.c
  src/platform/gb/seeds.c
  src/explore/frontier.c
  src/explore/ramarch.c
  src/explore/stop.c
  src/explore/static_walk.c
  src/platform/gb/gambatte_init.c
  src/platform/gb/gambatte_cgb_init.c
  src/explore/tas.c
  src/report/report.c
  src/report/map.c
  src/report/heat.c
  src/gui/font5x7.c
  src/gui/canvas.c
  src/gui/logpanel.c
  src/gui/livewin.c
  src/gui/liveview.c
  src/explore/tasshot.c
  src/gui/fbwatch.c
  src/gui/windows.c
)
find_package(Threads REQUIRED)
find_library(LZ4_LIB lz4 REQUIRED)
find_path(DP_LZ4_INCLUDE lz4.h REQUIRED)
target_include_directories(deepeel_core PUBLIC "${DP_LZ4_INCLUDE}") # fast state compression for the exploration spool
find_library(ZSTD_LIB zstd REQUIRED) # BizHawk bk2 savestate (Core.bin) of anchored movies
find_path(DP_ZSTD_INCLUDE zstd.h REQUIRED)
target_include_directories(deepeel_core PUBLIC "${DP_ZSTD_INCLUDE}")
find_package(ZLIB REQUIRED) # PNG maps and snapshots: compressed image and zTXt chunks
if(WIN32)
  target_sources(deepeel_core PRIVATE src/compat/posix_win.c)
endif()
target_link_libraries(deepeel_core PUBLIC deepeel_profiles Threads::Threads ZLIB::ZLIB ${ZSTD_LIB} ${LZ4_LIB} m dp_gblmach_lib dp_mdmach_lib deepeel_libretro desync_cli ${CMAKE_DL_LIBS})
target_link_libraries(dp_mdmach_lib PUBLIC deepeel_core)   # the V-int diagnostic writer uses the shared DSY writer
target_compile_definitions(deepeel_core PRIVATE DP_GBL_COLOR_BUILD=$<BOOL:${DP_GBL_CGB}>)
target_include_directories(deepeel_core PUBLIC
  src include ${GEN} ${DP_GBL_RUNTIME} ${SDL2_INCLUDE_DIRS})
if(SDL2_FOUND AND BUILD_GUI)
  set(DP_HAS_GUI 1)
  add_compile_definitions(DP_HAS_GUI=1)
endif()

add_library(deepeel_lib STATIC src/deepeel.c src/core/dpmovie.c src/core/tasopen.c src/platform/snes/movie.c src/core/tasfetch.c src/core/tasdb.c src/core/gbsfetch.c src/core/compat.c src/dasm.c)   # libdeepeel.a: deepeel_main() (include/deepeel.h)
target_compile_definitions(deepeel_lib PRIVATE DP_GBL_COLOR_BUILD=$<BOOL:${DP_GBL_CGB}>)
target_include_directories(deepeel_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
set_target_properties(deepeel_lib PROPERTIES OUTPUT_NAME deepeel POSITION_INDEPENDENT_CODE ON)
add_executable(deepeel src/deepeel_cli.c)
# DOS has no recompiler: its native chain ships a host that embeds the same DOS machine as the explorer.
add_executable(dos_native_host tools/dos_native_host.c)
target_link_libraries(dos_native_host PRIVATE deepeel_ws deepeel_core m)
# the reference side of a recompiled M0+ program's desync capture
add_executable(m0plus_dsy tools/m0plus_dsy.c)
target_link_libraries(m0plus_dsy PRIVATE deepeel_lib)
target_include_directories(m0plus_dsy PRIVATE ${M0BOY_DIR}/targets/m0plus/runtime)
if(WIN32)
  enable_language(RC)
  foreach(host deepeel dos_native_host)
    target_sources(${host} PRIVATE src/compat/deepeel.rc)
    set_property(SOURCE src/compat/deepeel.rc PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/compat/deepeel.manifest")
  endforeach()
else()
  target_compile_definitions(deepeel_core PRIVATE DP_FIRMWARE_DIR="${M0BOY_DIR}/roms" DP_DESYNC_TOOLS="${CMAKE_CURRENT_SOURCE_DIR}/tools")
  target_compile_definitions(deepeel PRIVATE DP_DOS_HOST_PATH="$<TARGET_FILE:dos_native_host>")
endif()
add_dependencies(deepeel dos_native_host)
target_link_libraries(deepeel PRIVATE deepeel_lib m0recomp_build)   # the compiler-only build driver, on both systems
target_link_libraries(deepeel_lib PUBLIC ZLIB::ZLIB)
add_library(deepeel_libretro STATIC src/mach/lr_machine.c)
target_include_directories(deepeel_libretro PUBLIC src)
target_link_libraries(deepeel_libretro PUBLIC desync_libretro)
target_link_libraries(deepeel PRIVATE deepeel_libretro ${CMAKE_DL_LIBS})

add_executable(saturnpads EXCLUDE_FROM_ALL tools/saturnpads.c)
target_link_libraries(saturnpads PRIVATE deepeel_lib)
if(UNIX)
  add_dependencies(deepeel saturnpads)
endif()

add_library(deepeel_z80 STATIC
  src/cpu/z80/z80.c
  src/cpu/z80/z80_isa.c
  src/mach/sega_machine.c
  src/mach/md_machine.c
  src/cpu/z80/provenance.c
  src/cpu/z80/command.c)
target_include_directories(deepeel_z80 PUBLIC src)
target_link_libraries(deepeel_z80 PUBLIC deepeel_profiles)
m0boy_machine(deepeel_z80 z80 PUBLIC_HEADERS)
add_library(deepeel_sg STATIC src/platform/sega/backend_sg.c)
m0boy_machine(deepeel_sg sg1000)
target_compile_definitions(deepeel_sg PRIVATE
  machine=dp_sg_machine sg_stack_limit=dp_sg_stack_limit
  sg_sync=dp_sg_sync sg_event=dp_sg_event sg_halt=dp_sg_halt
  sg_exec=dp_sg_exec sg_interp_block=dp_sg_interp_block sg_step=dp_sg_step)
target_link_libraries(deepeel_sg PUBLIC deepeel_z80)
add_library(deepeel_gg STATIC src/platform/sega/backend_gg.c)
m0boy_machine(deepeel_gg gamegear TRACE)
target_link_libraries(deepeel_gg PUBLIC deepeel_z80)
# A separate MSX1 instance: shared Z80 CPU, distinct SG/TMS/AY runtime symbols.
add_library(deepeel_msx_raw STATIC src/platform/msx/backend.c)
m0boy_machine(deepeel_msx_raw msx TRACE)
target_include_directories(deepeel_msx_raw PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/msx)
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
add_library(deepeel_sega STATIC src/platform/sega/command.c src/platform/sega/closure.c src/platform/sega/tas.c src/core/bizhawk.c src/explore/frontier.c src/core/bk2.c src/core/md5.c src/core/zip.c src/core/sha1.c src/core/statefile.c src/core/dirty.c src/core/keep.c src/gui/fbwatch.c src/explore/ramarch.c src/explore/flightrec.c src/explore/core.c src/explore/core_config.c src/explore/cli.c src/explore/core_spool.c src/explore/core_threads.c src/explore/core_report.c src/explore/core_closure.c src/explore/core_screen.c src/explore/core_dsy.c src/explore/core_observe.c src/explore/core_sites.c src/explore/core_forced.c src/explore/core_profiles.c src/explore/core_workers.c)
target_link_libraries(deepeel_sega PUBLIC deepeel_core)
target_link_libraries(deepeel_sega PUBLIC ZLIB::ZLIB)
# Native 256-wide Master System instance of the GG runtime (GG_OUT_WIDTH=256,
# the PC Master System panel: no GG window crop, no filter — gg.h) — the
# fidelity bench plays the SMS profile on the console's own screen. Same
# namespacing technique: every global prefixed dp_sms_, backend getter renamed.
add_library(deepeel_sms_raw STATIC src/platform/sega/backend_gg.c)
m0boy_machine(deepeel_sms_raw gamegear TRACE)
target_compile_definitions(deepeel_sms_raw PRIVATE GG_OUT_WIDTH=256 dp_sega_backend_gg=dp_sega_backend_sms)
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
function(dp_sega_tls_flavour ID PREFIX PATTERNS ADAPTER)
  set(RAW deepeel_${ID}t_raw)
  set(ARCH ${CMAKE_CURRENT_BINARY_DIR}/libdeepeel_${ID}t.a)
  add_library(${RAW} STATIC ${ADAPTER})
  m0boy_machine(${RAW} ${ARGN})
  target_compile_definitions(${RAW} PRIVATE M0_TL=__thread M0_NO_INPUT_PROBE ${DP_TLS_DEFS_${ID}})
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
set(DP_TLS_DEFS_gg dp_sega_backend_gg=dp_sega_backend_ggt)
dp_sega_tls_flavour(gg dp_ggt_ "machine|sg[A-Za-z0-9_]*|gg[A-Za-z0-9_]*|tms[A-Za-z0-9_]*"
  src/platform/sega/backend_gg.c gamegear TRACE)
# 256-column Master System flavour of the GG runtime for the live watch (the Game Gear flavour box-filters to 160)
set(DP_TLS_DEFS_sms GG_OUT_WIDTH=256 dp_sega_backend_gg=dp_sega_backend_smst)
dp_sega_tls_flavour(sms dp_smst_ "machine|sg[A-Za-z0-9_]*|gg[A-Za-z0-9_]*|tms[A-Za-z0-9_]*"
  src/platform/sega/backend_gg.c gamegear TRACE)
set(DP_TLS_DEFS_sg dp_sega_backend_sg=dp_sega_backend_sgt)
dp_sega_tls_flavour(sg dp_sgt_ "machine|sg[A-Za-z0-9_]*|tms[A-Za-z0-9_]*"
  src/platform/sega/backend_sg.c sg1000)
set(DP_TLS_DEFS_msx dp_msx_backend=dp_msx_backendt)
dp_sega_tls_flavour(msx dp_msxt_ "machine|sg_[A-Za-z0-9_]*|sg1000_[A-Za-z0-9_]*|tms[A-Za-z0-9_]*|msx_[A-Za-z0-9_]*|dp_msx_(info|observe|bios_[a-z_]*|init|close|cpu|read|write|in|out|advance|rom_index|ram_index|state_size|save|load|buttons|return)"
  src/platform/msx/backend.c msx TRACE)
target_include_directories(deepeel_msxt_raw PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/platform/msx)
target_link_libraries(deepeel_sega PUBLIC deepeel_sg deepeel_gg deepeel_msx deepeel_sms deepeel_z80 Threads::Threads)
target_link_libraries(deepeel_lib PUBLIC deepeel_sega)
target_link_libraries(deepeel_sega PUBLIC deepeel_lib)   # the Sega command opens its movie like every console (core/tasopen.c)
# --- the m0boy NES machine (6502 + PPU + APU runtime) ------------------------
# The runtime's globals (`machine`, nes_*/apu_*/ppu_*) are namespaced with
# objcopy — the MSX/Sega technique — so they cannot collide with the other
# embedded runtimes (the GG runtime exports its own `machine`).
add_library(deepeel_nes_raw STATIC
  src/cpu/m6502/m6502.c
  src/cpu/m6502/m6502_isa.c
  src/mach/nesmach.c
  src/mach/nes_machine.c
  src/platform/nes/tas.c)
target_include_directories(deepeel_nes_raw PUBLIC src)
m0boy_machine(deepeel_nes_raw nes TRACE PUBLIC_HEADERS)
set(DP_NES_ARCHIVE ${CMAKE_CURRENT_BINARY_DIR}/libdeepeel_nes.a)
dp_embed_runtime(nes deepeel_nes_raw ${DP_NES_ARCHIVE} dp_nesrt_ "machine|nes_[A-Za-z0-9_]*|apu_[A-Za-z0-9_]*|ppu_[A-Za-z0-9_]*")
add_library(deepeel_nes STATIC IMPORTED GLOBAL)
set_target_properties(deepeel_nes PROPERTIES IMPORTED_LOCATION ${DP_NES_ARCHIVE})
add_dependencies(deepeel_nes dp_nes_runtime)
target_link_libraries(deepeel_lib PUBLIC deepeel_z80 deepeel_nes deepeel_core)
target_link_libraries(deepeel_nes INTERFACE deepeel_profiles)
add_library(deepeel_pce_runtime STATIC src/mach/pcemach.c)
target_include_directories(deepeel_pce_runtime PUBLIC src PRIVATE include)
m0boy_machine(deepeel_pce_runtime pce TRACE PUBLIC_HEADERS)
# m0boy's PC Engine CD player runs on the CD machine above, until that machine moves to m0boy
if(SDL2_FOUND)
  add_executable(pce_cd_pc ${M0BOY_DIR}/targets/pce/platform/pce_cd_pc.c
    ${M0BOY_DIR}/targets/consoles/pc/pc_frontend.c)
  target_include_directories(pce_cd_pc PRIVATE ${M0BOY_DIR}/targets/consoles/pc ${SDL2_INCLUDE_DIRS})
  target_link_libraries(pce_cd_pc PRIVATE deepeel_pce_runtime ${SDL2_LIBRARIES})
endif()
add_library(deepeel_pce STATIC
  src/platform/pce/hucdec.c
  src/mach/pce_machine.c
  src/mach/huc_isa.c
  src/mach/m68k_isa.c
  src/platform/pce/tas.c)
target_compile_definitions(deepeel_pce PRIVATE PCE_TRACE M0_TL=__thread M0_NO_INPUT_PROBE)
target_link_libraries(deepeel_pce PUBLIC deepeel_core deepeel_pce_runtime)
target_link_libraries(deepeel_lib PUBLIC deepeel_pce)

# --- the m0boy Neo Geo Pocket machine (TLCS-900H + K2GE + T6W28) -------------
# The runtime is compiled with the trace hooks on (NGP_TRACE) and a
# thread-local machine global (M0_TL), then the whole archive is prefixed
# dp_ngp_ so the names cannot meet the other embedded runtimes (the GG one
# exports its own `machine`, and the sound Z80 shares the SG-1000 core).
set(DP_NGP_ARCHIVE ${CMAKE_CURRENT_BINARY_DIR}/libdeepeel_ngp.a)
add_library(deepeel_ngp_raw STATIC
  src/cpu/tlcs900/tlcs900.c
  src/mach/ngp_isa.c
  src/mach/ngp_machine.c
  src/mach/ngpmach.c)
target_include_directories(deepeel_ngp_raw PUBLIC src)
m0boy_machine(deepeel_ngp_raw ngp TRACE PUBLIC_HEADERS)
target_link_libraries(deepeel_ngp_raw PUBLIC deepeel_core)
dp_embed_runtime(ngp deepeel_ngp_raw ${DP_NGP_ARCHIVE} dp_ngp_ "machine|ngp_[A-Za-z0-9_]*|z80_[A-Za-z0-9_]*")
add_library(deepeel_ngp STATIC IMPORTED GLOBAL)
set_target_properties(deepeel_ngp PROPERTIES IMPORTED_LOCATION ${DP_NGP_ARCHIVE})
add_dependencies(deepeel_ngp dp_ngp_runtime)
target_link_libraries(deepeel_ngp INTERFACE deepeel_profiles deepeel_core deepeel_z80)
target_link_libraries(deepeel_lib PUBLIC deepeel_ngp)

# --- the m0boy WonderSwan machine (V30MZ + SoC) ------------------------------
# No trace-compile switch is needed: the runtime exposes the observation
# points as function-pointer sinks (instruction/memory read/memory write)
# that the bridge installs per observer.  The archive is prefixed dp_ws_ so
# the runtime's ws_* symbols cannot meet anything else; the bridge's own
# dp_ws_* entry points are not matched by the prefix patterns (anchored).
set(DP_WS_ARCHIVE ${CMAKE_CURRENT_BINARY_DIR}/libdeepeel_ws.a)
add_library(deepeel_ws_raw STATIC
  src/cpu/v30mz/v30mz.c
  src/mach/dos_machine.c
  src/mach/ws_isa.c
  src/mach/ws_machine.c
  src/mach/wsmach.c)
target_include_directories(deepeel_ws_raw PUBLIC src)
m0boy_machine(deepeel_ws_raw dos PUBLIC_HEADERS)
m0boy_machine(deepeel_ws_raw wonderswan PUBLIC_HEADERS)
target_link_libraries(deepeel_ws_raw PUBLIC deepeel_core)
dp_embed_runtime(ws deepeel_ws_raw ${DP_WS_ARCHIVE} dp_ws_ "ws_[A-Za-z0-9_]*")
add_library(deepeel_ws STATIC IMPORTED GLOBAL)
set_target_properties(deepeel_ws PROPERTIES IMPORTED_LOCATION ${DP_WS_ARCHIVE})
add_dependencies(deepeel_ws dp_ws_runtime)
target_link_libraries(deepeel_ws INTERFACE deepeel_profiles)
target_link_libraries(deepeel_lib PUBLIC deepeel_ws)

# --- the m0boy ARMv4T machines: GP32 (S3C2400 / ARM920T), GBA (ARM7TDMI) ------------------------------
# The runtime is a plain re-entrant library (every symbol carries its own
# prefix): compiled as it is, with link time optimisation when available.
add_library(deepeel_gp32 STATIC
  src/mach/arm_isa.c
  src/mach/arm_common.c
  src/mach/gp32_machine.c
  src/platform/gp32/pages.c)
target_include_directories(deepeel_gp32 PUBLIC src)
m0boy_machine(deepeel_gp32 gp32 PUBLIC_HEADERS)
target_link_libraries(deepeel_gp32 PUBLIC deepeel_core ZLIB::ZLIB m)
# DP_HAS_LTO is checked at the top of the file; this target follows the tree's
# global choice (off when embedded, see above).
# Not when embedded: the host project links this archive with its own toolchain,
# which may not read link time optimisation objects (Clang without a plugin).
if(DP_HAS_LTO AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set_target_properties(deepeel_gp32 PROPERTIES INTERPROCEDURAL_OPTIMIZATION ON)
endif()
target_link_libraries(deepeel_lib PUBLIC deepeel_gp32)

add_library(deepeel_gba STATIC src/mach/gba_machine.c)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  # The generated modules resolve the GBA bus in their host. Keep one
  # scheduler, DMA and device implementation for the whole process.
  target_link_options(deepeel_gba INTERFACE "LINKER:--export-dynamic-symbol=gba_*")
  set(DP_GBA_NATIVE_DIR "${CMAKE_CURRENT_BINARY_DIR}/gba-native")
  file(MAKE_DIRECTORY "${DP_GBA_NATIVE_DIR}/include/gba/runtime" "${DP_GBA_NATIVE_DIR}/include/common/runtime")
  set(DP_GBA_NATIVE_HEADERS)
  foreach(header common/runtime/armv4t_arm.h common/runtime/armv4t_thumb.h common/runtime/armv4t_alu.h
                  common/runtime/armv4t_state.h common/runtime/armv4t_exec.h common/runtime/armv4t_bus.h
                  gba/runtime/gba_bus.h gba/runtime/gba_core.h gba/runtime/gba_aot_code.h)
    list(APPEND DP_GBA_NATIVE_HEADERS "${DP_GBA_NATIVE_DIR}/include/${header}")
    set(header_source "${M0BOY_DIR}/targets/${header}")
    add_custom_command(OUTPUT "${DP_GBA_NATIVE_DIR}/include/${header}"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${header_source}" "${DP_GBA_NATIVE_DIR}/include/${header}"
      DEPENDS "${header_source}" VERBATIM)
  endforeach()
  add_custom_command(OUTPUT "${DP_GBA_NATIVE_DIR}/include/gba/runtime/gba_native_code.h"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/src/mach/gba_native_code.h"
            "${DP_GBA_NATIVE_DIR}/include/gba/runtime/gba_native_code.h"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/mach/gba_native_code.h" VERBATIM)
  list(APPEND DP_GBA_NATIVE_HEADERS "${DP_GBA_NATIVE_DIR}/include/gba/runtime/gba_native_code.h")
  add_custom_target(deepeel_gba_native_headers DEPENDS ${DP_GBA_NATIVE_HEADERS})
  target_sources(deepeel_gba PRIVATE src/mach/gba_native.cpp src/mach/gba_native_emit.cpp)
  target_include_directories(deepeel_gba PRIVATE "${M0BOY_DIR}/recompiler/src/cpu/armv4t")
  target_compile_definitions(deepeel_gba PRIVATE DP_GBA_NATIVE DP_CC="${CMAKE_C_COMPILER}"
    DP_GBA_NATIVE_INC="${DP_GBA_NATIVE_DIR}/include")
  target_link_libraries(deepeel_gba PRIVATE ${CMAKE_DL_LIBS})
  add_dependencies(deepeel_gba deepeel_gba_native_headers)
endif()
target_include_directories(deepeel_gba PUBLIC src)
m0boy_machine(deepeel_gba gba TRACE PUBLIC_HEADERS)
target_include_directories(deepeel_gba PRIVATE
  "${M0BOY_TARGETS_DIR}/gba/video" "${M0BOY_TARGETS_DIR}/common/video")
target_compile_definitions(deepeel_gba PUBLIC GBA_TRACE GBA_VIDEO_CAPTURE=1)
option(BUILD_GBA_VULKAN "Build the GBA Vulkan compositor in deepeel" ON)
if(BUILD_GBA_VULKAN)
  find_package(Vulkan QUIET)
  find_program(M0_GBA_GLSLANG NAMES glslangValidator)
  if(Vulkan_FOUND AND M0_GBA_GLSLANG)
    set(DP_GBA_VK_INC "${CMAKE_CURRENT_BINARY_DIR}/gba-vk")
    file(MAKE_DIRECTORY "${DP_GBA_VK_INC}")
    set(DP_GBA_VK_HEADERS)
    foreach(pair
            "shaders/m0_present.vert;m0_present_vert_spirv;common/video/shaders/m0_present.vert"
            "shaders/m0_present.frag;m0_present_frag_spirv;common/video/shaders/m0_present.frag"
            "gba_ppu.comp;gba_ppu_spirv;gba/video/gba_ppu.comp")
      list(GET pair 0 shader_name)
      list(GET pair 1 var_name)
      list(GET pair 2 shader_rel)
      set(shader_path "${M0BOY_TARGETS_DIR}/${shader_rel}")
      set(header_path "${DP_GBA_VK_INC}/${var_name}.h")
      add_custom_command(OUTPUT "${header_path}"
        COMMAND "${M0_GBA_GLSLANG}" -V --target-env vulkan1.0 --vn "${var_name}" -o "${header_path}" "${shader_path}"
        DEPENDS "${shader_path}" VERBATIM)
      list(APPEND DP_GBA_VK_HEADERS "${header_path}")
    endforeach()
    target_sources(deepeel_gba PRIVATE
      "${M0BOY_TARGETS_DIR}/gba/video/gba_capture.c"
      "${M0BOY_TARGETS_DIR}/common/video/m0_vcapture.c"
      "${M0BOY_TARGETS_DIR}/common/video/m0_vk.c"
      "${M0BOY_TARGETS_DIR}/common/video/m0_vk_swapchain.c"
      ${DP_GBA_VK_HEADERS})
    target_include_directories(deepeel_gba PRIVATE "${DP_GBA_VK_INC}")
    target_compile_definitions(deepeel_gba PRIVATE DP_HAS_GBA_VULKAN=1)
    target_link_libraries(deepeel_gba PRIVATE Vulkan::Vulkan)
    message(STATUS "GBA Vulkan compositor: enabled in deepeel")
  else()
    message(STATUS "GBA Vulkan compositor: Vulkan or glslangValidator not found")
  endif()
else()
  message(STATUS "GBA Vulkan compositor: disabled")
endif()
target_link_libraries(deepeel_gba PUBLIC deepeel_gp32 m)
if(DP_HAS_LTO AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set_target_properties(deepeel_gba PROPERTIES INTERPROCEDURAL_OPTIMIZATION ON)
endif()
target_link_libraries(deepeel_lib PUBLIC deepeel_gba)

# --- Vectrex (6809 + 6522 VIA + AY-3-8912) ----------------------------------
add_library(deepeel_vectrex STATIC
  src/mach/vectrex_machine.c
  src/mach/m6809_isa.c
  ${M0BOY_DIR}/targets/vectrex/runtime/vectrex.c
  ${M0BOY_DIR}/targets/vectrex/runtime/m6809.c
  ${M0BOY_DIR}/targets/vectrex/runtime/m6809_run.c
  ${M0BOY_DIR}/targets/vectrex/runtime/via.c
  ${M0BOY_DIR}/targets/vectrex/runtime/psg.c)
target_include_directories(deepeel_vectrex PUBLIC src PRIVATE ${M0BOY_DIR}/targets/vectrex/runtime)
target_compile_definitions(deepeel_vectrex PRIVATE M0_ROM_EXTERNAL=1 VX_TL=__thread VX_CART_TL=__thread)
target_link_libraries(deepeel_vectrex PUBLIC deepeel_core m)
target_link_libraries(deepeel_lib PUBLIC deepeel_vectrex)

# --- Cortex-M0+ boards: Gamebuino META and Pokitto -------------------------
add_library(deepeel_m0plus STATIC
  src/mach/m0plus_machine.c
  src/mach/m0plus_isa.c
  ${M0BOY_DIR}/targets/m0plus/runtime/m0_cpu.c
  ${M0BOY_DIR}/targets/m0plus/runtime/m0_machine.c
  ${M0BOY_DIR}/targets/m0plus/runtime/samd21.c
  ${M0BOY_DIR}/targets/m0plus/runtime/lpc11u68.c
  ${M0BOY_DIR}/targets/m0plus/runtime/m0_sdcard.c)
target_include_directories(deepeel_m0plus PUBLIC src PRIVATE ${M0BOY_DIR}/targets/m0plus/runtime)
# m0_pop.h: the .pop reader deepeel and m0recomp share
target_include_directories(deepeel_lib PRIVATE ${M0BOY_DIR}/targets/m0plus/runtime)
target_link_libraries(deepeel_m0plus PUBLIC deepeel_core m)
target_link_libraries(deepeel_lib PUBLIC deepeel_m0plus)

# Neo Geo runs the shared 68000 and Z80 implementations in both applications.
if(NOT TARGET m0boy_neogeo_runtime)
  add_subdirectory("${M0BOY_DIR}/targets/neogeo/runtime" "${CMAKE_CURRENT_BINARY_DIR}/m0boy-neogeo")
  target_link_libraries(m0boy_neogeo_runtime PUBLIC deepeel_z80)
endif()
target_sources(deepeel_lib PRIVATE src/mach/neogeo_machine.c src/mach/neogeo_dsy.c src/mach/neogeo_profile.c)
target_link_libraries(deepeel_lib PUBLIC m0boy_neogeo_rom)

# Saturn shares m0boy's runtime (declared with m0boy's libraries above).
target_sources(deepeel_lib PRIVATE
  src/mach/saturn_machine.c
  src/mach/saturn_disc.c
  src/mach/saturn_static.cpp
  src/mach/saturn_video_diff.c
  src/mach/sh2_isa.c)
target_link_libraries(deepeel_lib PUBLIC m0boy_saturn_runtime)
# the coverage reader shared with the recompiler
target_include_directories(deepeel_lib PRIVATE "${M0BOY_DIR}/recompiler/include")

option(BUILD_SATURN_VULKAN "Build the Saturn Vulkan shaders when the Vulkan SDK is available" ON)
if(BUILD_SATURN_VULKAN)
  add_subdirectory("${M0BOY_DIR}/targets/saturn/video" "${CMAKE_CURRENT_BINARY_DIR}/m0boy-saturn-video")
  if(TARGET m0boy_saturn_vulkan)
    target_link_libraries(deepeel_lib PUBLIC m0boy_saturn_vulkan)
    target_sources(deepeel_lib PRIVATE "${M0BOY_DIR}/targets/consoles/pc/pc_frontend.c")
    target_include_directories(deepeel_lib PRIVATE "${M0BOY_DIR}/targets/consoles/pc" ${SDL2_INCLUDE_DIRS})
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
if(EXISTS "${M0BOY_TARGETS_DIR}/snes/runtime/snes_sa1.c")
  add_library(deepeel_snes STATIC src/mach/snes_machine.c)
  m0boy_machine(deepeel_snes snes TRACE)
  target_compile_definitions(deepeel_snes PRIVATE machine=dp_snes_runtime_machine)
  target_compile_definitions(deepeel_lib PRIVATE DP_HAS_SNES)
  target_link_libraries(deepeel_lib PUBLIC deepeel_snes)
  if(BUILD_TESTS AND CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    add_executable(test_snes_machine tests/test_snes_machine.c)
    target_link_libraries(test_snes_machine PRIVATE deepeel_snes deepeel_core m)
    add_test(NAME snes_machine_dsy4 COMMAND test_snes_machine)
    set_tests_properties(snes_machine_dsy4 PROPERTIES TIMEOUT 30)
  endif()
endif()

# Capture producers for the m0boy NES and PCE runtimes (the candidate side of `deepeel desync`), built straight from the
# m0boy sources; the bridge-level ones (pce_bridge_dsy) need the full platform library and stay manual.
if(EXISTS "${M0BOY_DIR}/targets/gba/runtime")
  set(dsy_runtime "${M0BOY_DIR}/targets/gba/runtime")
  add_executable(gba_dsy EXCLUDE_FROM_ALL tools/gba_dsy.c)
  foreach(part bus ppu audio save bios run code)
    target_sources(gba_dsy PRIVATE ${dsy_runtime}/gba_${part}.c)
  endforeach()
  target_compile_definitions(gba_dsy PRIVATE GBA_TRACE)
  target_include_directories(gba_dsy PRIVATE ${dsy_runtime} "${M0BOY_DIR}/targets/common/runtime" "${DESYNC_DIR}/tools")
  target_link_libraries(gba_dsy PRIVATE libdsy4 m)
endif()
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
