# Build-time companion of the M0BOY_DIR wiring (invoked with cmake -P):
# compile the m0boy GB runtime once per cartridge-shape variant, clone each
# variant into DP_MACHINES prefixed instances (objcopy --redefine-syms from
# the objects' own symbol list, libc calls untouched), archive everything.
#
# In: DP_GBL_SRC DP_GBL_OUT CMAKE_C_COMPILER BASE_FLAGS DP_GBL_VARIANTS
#     DP_MACHINES DP_GBL_PATCH
# Out: ${DP_GBL_OUT}/libgblmach.a
#
# DP_GBL_PATCH (cmake/m0boy-tas-compat.patch): deepeel's movie-sync knobs
# (gbl_sync_*: the recording emulators' timing quirks).  They are not
# hardware behaviour, so they live here, not in m0boy: the runtime is copied
# into the build tree and the patch applied to the copy.

set(SOURCES gbl_core.c gbl_cpu.c gbl_ppu.c gbl_apu.c)
# the headers the runtime shares with the other consoles (before DP_GBL_SRC
# is redirected to the patched copy)
get_filename_component(DP_GBL_COMMON "${DP_GBL_SRC}/../../common/runtime" ABSOLUTE)
separate_arguments(BASE_FLAGS UNIX_COMMAND "${BASE_FLAGS}")
# Clang cannot do this script's GCC-style partial link (`-flinker-output=nolto-rel`, a GNU
# linker option): without LTO the per-file objects are ordinary and objcopy works, so the
# GB machine simply keeps the profile flags (PGO trains it the same) and loses only LTO
# when the tree is built with clang (embedded in m0boy).
execute_process(COMMAND ${CMAKE_C_COMPILER} --version OUTPUT_VARIABLE cc_ver ERROR_QUIET)
if(cc_ver MATCHES "clang")
  foreach(flag ${BASE_FLAGS})
    if(flag MATCHES "^@")
      string(SUBSTRING "${flag}" 1 -1 rsp)
      file(READ "${rsp}" rsp_flags)
      string(REPLACE "\n" ";" rsp_list "${rsp_flags}")
      string(REPLACE " " ";" rsp_list "${rsp_list}")
      list(FILTER rsp_list EXCLUDE REGEX "^(-flto|$)")
      list(JOIN rsp_list " " rsp_flags)
      set(nolto_rsp "${DP_GBL_OUT}/gen_nolto.rsp")
      file(WRITE "${nolto_rsp}" "${rsp_flags}\n")
      list(REMOVE_ITEM BASE_FLAGS "${flag}")
      list(APPEND BASE_FLAGS "@${nolto_rsp}")
    else()
      list(FILTER BASE_FLAGS EXCLUDE REGEX "^-flto")
    endif()
  endforeach()
  set(DP_GBL_NO_MERGE 1)
endif()
file(MAKE_DIRECTORY ${DP_GBL_OUT})
if(DP_GBL_PATCH)
  set(rt ${DP_GBL_OUT}/runtime)
  file(REMOVE_RECURSE ${rt})
  file(COPY ${DP_GBL_SRC}/ DESTINATION ${rt})
  # Some m0boy checkouts already contain the LCD-off anchor incorporated in
  # the compatibility patch. Normalize only the copied runtime in that case.
  get_filename_component(patch_dir "${DP_GBL_PATCH}" DIRECTORY)
  set(anchor_patch "${patch_dir}/m0boy-lcd-anchor.patch")
  execute_process(COMMAND patch -R -p1 --dry-run -s -i ${anchor_patch}
    WORKING_DIRECTORY ${rt} RESULT_VARIABLE anchor_present OUTPUT_QUIET ERROR_QUIET)
  if(anchor_present EQUAL 0)
    execute_process(COMMAND patch -R -p1 -s -i ${anchor_patch}
      WORKING_DIRECTORY ${rt} RESULT_VARIABLE anchor_result)
    if(NOT anchor_result EQUAL 0)
      message(FATAL_ERROR "dp_gbl: could not normalize copied LCD-off anchor")
    endif()
  endif()
  # Older m0boy checkouts do not build the sprite selection without CGB
  # support; newer ones carry this correction themselves.
  file(READ ${rt}/gbl_ppu.c ppu)
  string(REPLACE "    if (gbl_cgb) {\n        for (int k = 0; k < 10; k++)"
    "    if (GBL_CGB_ON) {\n        for (int k = 0; k < 10; k++)" ppu "${ppu}")
  file(WRITE ${rt}/gbl_ppu.c "${ppu}")
  execute_process(COMMAND patch -p1 --no-backup-if-mismatch -s -i ${DP_GBL_PATCH}
    WORKING_DIRECTORY ${rt} RESULT_VARIABLE r OUTPUT_VARIABLE out ERROR_VARIABLE out)
  if(NOT r EQUAL 0)
    message(FATAL_ERROR "dp_gbl: ${DP_GBL_PATCH} does not apply to ${DP_GBL_SRC} \
(m0boy runtime changed: refresh the patch)\n${out}")
  endif()
  set(DP_GBL_SRC ${rt})
endif()
# the variant list travels comma-separated (semicolons cannot survive the
# shell ninja runs the command through)
string(REPLACE "," ";" DP_GBL_VARIANTS "${DP_GBL_VARIANTS}")

list(LENGTH DP_GBL_VARIANTS nv)
math(EXPR nv "${nv} - 1")
set(ALL_OBJS "")

foreach(v RANGE ${nv})
  list(GET DP_GBL_VARIANTS ${v} spec)
  string(REPLACE ":" ";" kv "${spec}")
  list(GET kv 0 mbc)
  list(GET kv 1 eram)
  if(DP_GBL_CGB)
    set(cgbdef "#define GBL_CGB 1\n")
  else()
    set(cgbdef "")
  endif()
  set(cfg ${DP_GBL_OUT}/cfg${v})
  file(MAKE_DIRECTORY ${cfg})
  file(WRITE ${cfg}/gbl_config.h "\
#ifndef GBL_CONFIG_H
#define GBL_CONFIG_H
#define GBL_MBC ${mbc}
#define GBL_ROM_BANKS 512
#define GBL_ROM_BANKS_VAR 1
${cgbdef}#define GBL_ERAM_SIZE ${eram}
#define GBL_ERAM_ON_SD 0
#define GBL_BATTERY 0
#define GBL_RTC 1
#define GBL_ROM_STREAM 0
#define GBL_ROM_PACKED 0
#define GBL_TITLE \"DEEPEEL\"
#endif
")
  set(vobjs "")
  foreach(src ${SOURCES})
    string(REPLACE ".c" "" base "${src}")
    set(obj ${DP_GBL_OUT}/v${v}_${base}.o)
    # the interpreter is the only consumer of gbl_rd/gbl_wr: rename them
    # there so every CPU load/store is observed (the definitions in
    # gbl_core.c keep their names, the forwarders call them).
    set(hooks "")
    if(src STREQUAL "gbl_cpu.c")
      set(hooks -Dgbl_rd=dp_gbl_rd -Dgbl_wr=dp_gbl_wr)
    endif()
    execute_process(
      COMMAND ${CMAKE_C_COMPILER} -c -O2 -w -fno-stack-protector
        -I${DP_GBL_SRC} -I${cfg} -I${DP_GBL_COMMON}
        -DGBL_COVERAGE -DGBL_TRACE -DGBL_VRAM_HOOK=1 -DGBL_ACCESS_BLOCK=1 -DGBL_DEEPEEL_DMA_HOOK=1
        ${hooks}
        ${BASE_FLAGS}
        ${DP_GBL_SRC}/${src} -o ${obj}
      RESULT_VARIABLE r)
    if(NOT r EQUAL 0)
      message(FATAL_ERROR "dp_gbl: compile failed (${src}, variant ${v} = MBC${mbc}/${eram})")
    endif()
    list(APPEND vobjs ${obj})
  endforeach()

  # with -flto: the variant is optimised across its files here, into one ordinary object (objcopy cannot
  # rename symbols inside LTO bytecode)
  if(NOT DP_GBL_NO_MERGE AND (BASE_FLAGS MATCHES "-flto" OR BASE_FLAGS MATCHES "^@"))
    set(obj ${DP_GBL_OUT}/v${v}_all.o)
    execute_process(COMMAND ${CMAKE_C_COMPILER} -r -nostdlib -O2 ${BASE_FLAGS} -flinker-output=nolto-rel ${vobjs} -o ${obj}
      RESULT_VARIABLE r)
    if(NOT r EQUAL 0)
      message(FATAL_ERROR "dp_gbl: partial link failed (variant ${v})")
    endif()
    # the merged object also exports compiler-made names (gcov constructors...): only the runtime's stay global
    execute_process(COMMAND objcopy --wildcard --keep-global-symbol=gbl_* --keep-global-symbol=dp_gbl_* --keep-global-symbol=gbr ${obj}
      RESULT_VARIABLE r)
    if(NOT r EQUAL 0)
      message(FATAL_ERROR "dp_gbl: symbol localisation failed (variant ${v})")
    endif()
    set(vobjs ${obj})
  endif()

  # every gbl_*/dp_gbl_*/gbr symbol (defined here or cross-object), leaving
  # libc alone: those are the names the instance prefix must rewrite.
  string(JOIN " " vobjs_sp ${vobjs})
  set(syms ${DP_GBL_OUT}/v${v}_syms.txt)
  execute_process(
    COMMAND sh -c "nm --defined-only ${vobjs_sp} | awk '\$2~/^[TDRBWVG]\$/{print \$3}'; nm -u ${vobjs_sp} | awk '{print \$2}'"
    COMMAND grep -E "^(gbl_|dp_gbl_)|^gbr$"
    COMMAND sort -u
    OUTPUT_FILE ${syms}
    RESULT_VARIABLE r)
  if(NOT r EQUAL 0)
    message(FATAL_ERROR "dp_gbl: symbol collection failed (variant ${v})")
  endif()

  math(EXPR last "${DP_MACHINES} - 1")
  foreach(i RANGE ${last})
    set(pfx v${v}m${i}_)
    set(redef ${DP_GBL_OUT}/v${v}m${i}_redef.txt)
    execute_process(
      COMMAND awk -v p=${pfx} "{print \$1 \" \" p \$1}" ${syms}
      OUTPUT_FILE ${redef})
    foreach(obj ${vobjs})
      get_filename_component(base ${obj} NAME)
      string(REPLACE "v${v}_" "" base "${base}")
      set(out ${DP_GBL_OUT}/${pfx}${base})
      execute_process(COMMAND objcopy --redefine-syms=${redef} ${obj} ${out})
      list(APPEND ALL_OBJS ${out})
    endforeach()
  endforeach()
endforeach()

execute_process(COMMAND ar rcs ${DP_GBL_OUT}/libgblmach.a ${ALL_OBJS} RESULT_VARIABLE r)
if(NOT r EQUAL 0)
  message(FATAL_ERROR "dp_gbl: ar failed")
endif()
