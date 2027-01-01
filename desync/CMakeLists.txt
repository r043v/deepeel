cmake_minimum_required(VERSION 3.24)
project(desync VERSION 0.3.0 LANGUAGES C)
# Three libraries, each usable without the next, and the tool:
#   libdsy4          the DSY4 capture format: writer, reader, domain map, typed contents, reference-frame pipe
#   libdesync        what compares two captures, their logs and traces; knows no machine
#   desync_decode    what a byte means on a given machine (registered through desync/decode.h)
#   desync_cli       the subcommands; `desync` is a main around it
# A project embedding this one uses add_subdirectory(... EXCLUDE_FROM_ALL): it builds only the targets it links, and no test.
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_EXTENSIONS ON)
if(PROJECT_IS_TOP_LEVEL AND NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)
find_library(ZSTD_LIB zstd REQUIRED)

add_library(libdsy4 STATIC
  src/dsy4/writer.c src/dsy4/reader.c src/dsy4/select.c src/dsy4/typemap.c src/dsy4/domain_map.c src/dsy4/refout.c src/dsy4/evlog.c)
set_target_properties(libdsy4 PROPERTIES OUTPUT_NAME dsy4)
target_link_libraries(libdsy4 PUBLIC Threads::Threads ${ZSTD_LIB})

add_library(libdesync STATIC
  src/desync/compare.c src/desync/decoder.c src/desync/hash.c src/desync/trace.c src/desync/tracecmp.c src/desync/ports.c src/desync/cycle.c
  src/desync/evdiff.c src/desync/syncpoints.c src/desync/log.c src/desync/info.c src/desync/spins.c src/desync/slips.c src/desync/screens.c src/desync/picdiff.c src/desync/blink.c src/desync/costs.c src/desync/explain.c src/desync/ingest.c src/desync/audible.c src/desync/romcopy.c src/desync/dedup.c
  src/desync/screencmp.c src/desync/json.c src/desync/util.c)
set_target_properties(libdesync PROPERTIES OUTPUT_NAME desync)
target_link_libraries(libdesync PUBLIC libdsy4 m)

add_library(desync_decode STATIC src/decode/builtin.c src/decode/saturn.c src/decode/neogeo.c src/decode/hw.c src/decode/ng_events.c)
target_link_libraries(desync_decode PUBLIC libdesync)
add_library(desync_cli STATIC src/cli/cli.c)
target_link_libraries(desync_cli PUBLIC desync_decode)

# The libretro host behind lr_dsy and lr_play: any core, no other dependency.
add_library(desync_libretro STATIC src/libretro/libretro.c)
target_link_libraries(desync_libretro PUBLIC ${CMAKE_DL_LIBS} m)

foreach(t libdsy4 libdesync desync_decode desync_cli desync_libretro)
  target_compile_options(${t} PRIVATE -Wall -Wextra -Wno-format-truncation -Wno-misleading-indentation)
  target_include_directories(${t} PUBLIC $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include> $<INSTALL_INTERFACE:include>)
endforeach()

add_executable(desync src/main.c)
target_link_libraries(desync PRIVATE desync_cli)
target_compile_definitions(desync PRIVATE DESYNC_VERSION="${PROJECT_VERSION}")
add_executable(mgba_dsy tools/mgba_dsy.c)
target_link_libraries(mgba_dsy PRIVATE libdsy4 ${CMAKE_DL_LIBS})
add_executable(lr_dsy tools/lr_dsy.c)
target_link_libraries(lr_dsy PRIVATE desync_libretro libdsy4)
if(NOT SDL2_FOUND)
  find_package(SDL2 QUIET)
endif()
if(SDL2_FOUND)
  add_executable(lr_play tools/lr_play.c)
  target_include_directories(lr_play PRIVATE ${SDL2_INCLUDE_DIRS})
  target_link_libraries(lr_play PRIVATE desync_libretro ${SDL2_LIBRARIES})
endif()

if(PROJECT_IS_TOP_LEVEL)
  include(CTest)
  if(BUILD_TESTING)
    # every object of a library must link without the layer above it
    foreach(l libdsy4 libdesync)
      add_executable(${l}_alone tests/lib_alone.c)
      target_link_libraries(${l}_alone PRIVATE "$<LINK_LIBRARY:WHOLE_ARCHIVE,${l}>")
      add_test(NAME ${l}_alone COMMAND ${l}_alone)
    endforeach()
    add_subdirectory(tests)
  endif()
  install(TARGETS desync lr_dsy libdsy4 libdesync desync_decode desync_cli RUNTIME DESTINATION bin ARCHIVE DESTINATION lib)
  install(DIRECTORY include/dsy4 include/desync DESTINATION include)
endif()
