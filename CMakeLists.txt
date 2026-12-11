cmake_minimum_required(VERSION 3.16)
project(desync VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
add_compile_options(-Wall -Wextra)

find_package(Threads REQUIRED)
find_package(ZLIB REQUIRED)
find_library(LZ4_LIB lz4 REQUIRED)

# The capture format: writer, reader and what compares two captures.
add_library(desync_core STATIC
  src/core/desync.c src/core/dsy_reader.c src/core/domain_map.c src/core/desync_explain.c src/core/desync_log.c
  src/core/desync_hash.c src/core/desync_hw.c src/core/desync_spins.c src/core/desync_trace.c
  src/core/desync_tracecmp.c src/core/desync_ng_events.c src/core/desync_watch.c src/core/desync_src.c
  src/core/desync_run.c src/core/desync_ref.c src/core/refpipe.c src/core/screencmp.c src/core/platforms.c
  src/core/emuprofile.c src/core/dpjson.c src/core/dputil.c src/core/dpmasks.c src/core/dpmovie.c
  src/core/dppng.c src/core/zip.c src/core/sha1.c src/core/sha256.c src/core/bk2.c src/core/bizhawk.c
  src/explore/flightrec.c src/explore/tas.c src/platform/md/movie.c src/platform/nes/tas.c
  src/platform/pce/tas.c src/platform/snes/movie.c src/mach/libretro.c)
target_include_directories(desync_core PUBLIC src)
target_compile_definitions(desync_core PRIVATE DP_DESYNC_TOOLS="${PROJECT_SOURCE_DIR}/tools")
target_link_libraries(desync_core PUBLIC Threads::Threads ZLIB::ZLIB ${LZ4_LIB} m ${CMAKE_DL_LIBS})

add_executable(desync src/main.c)
target_link_libraries(desync PRIVATE desync_core)

# Producers: any libretro core, headless or in a window.
add_executable(lr_dsy tools/lr_dsy.c)
target_link_libraries(lr_dsy PRIVATE desync_core)
find_package(SDL2 QUIET)
if(SDL2_FOUND)
  add_executable(lr_play tools/lr_play.c)
  target_include_directories(lr_play PRIVATE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(lr_play PRIVATE desync_core ${SDL2_LIBRARIES})
endif()

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

install(TARGETS desync lr_dsy RUNTIME DESTINATION bin)
