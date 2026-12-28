cmake_minimum_required(VERSION 3.16)
project(gp32_profile C CXX)
set(M0BOY_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../m0boy" CACHE PATH "m0boy checkout")
add_subdirectory("${M0BOY_DIR}/targets/gp32/runtime" runtime EXCLUDE_FROM_ALL)
set(DESYNC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../desync")
add_executable(replay replay.c "${DESYNC_DIR}/src/dsy4/evlog.c" "${DESYNC_DIR}/src/dsy4/select.c")
target_include_directories(replay PRIVATE "${DESYNC_DIR}/include")
target_link_libraries(replay PRIVATE m0_gp32_host)
add_executable(emit emit.cpp "${M0BOY_DIR}/recompiler/src/system/gp32_aot.cpp")
target_include_directories(emit PRIVATE "${M0BOY_DIR}/recompiler/include")
target_compile_features(emit PRIVATE cxx_std_17)

include(CTest)
if(BUILD_TESTING)
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME gp32_direct COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/test_direct.py" "$<TARGET_FILE:replay>")
        add_test(NAME gp32_waits COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/test_waits.py" "$<TARGET_FILE:emit>"
            "${M0BOY_DIR}/targets/gp32/runtime")
        set(M0RECOMP "" CACHE FILEPATH "Optional m0recomp executable for the GBA wait fixture")
        if(M0RECOMP)
            add_test(NAME gba_waits COMMAND "${Python3_EXECUTABLE}"
                "${CMAKE_CURRENT_SOURCE_DIR}/test_gba_waits.py" "${M0RECOMP}")
        endif()
    endif()
endif()
