cmake_minimum_required(VERSION 3.20)
project(z7ii_pixelshift C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_C_FLAGS_RELEASE "-O3 -DNDEBUG")
add_compile_options(-Wall -Wextra)

# Detect host architecture (Intel or Apple Silicon) for the summary and tuning.
execute_process(COMMAND uname -m OUTPUT_VARIABLE Z7PS_HOST_ARCH OUTPUT_STRIP_TRAILING_WHITESPACE)
message(STATUS "z7ii-pixelshift host architecture: ${Z7PS_HOST_ARCH}")
if(Z7PS_HOST_ARCH STREQUAL "arm64")
  add_compile_options(-mcpu=apple-m1)
else()
  add_compile_options(-march=native)
endif()

set(CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../extensions/plugins/pixel_merge/core)
set(LEGACY_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../extensions/plugins/pixel_merge)

# Portable core: the exact sources that build into the camera module.
file(GLOB PS_CORE_SOURCES CONFIGURE_DEPENDS ${CORE_DIR}/*.c)
add_library(ps_core STATIC ${PS_CORE_SOURCES})
target_include_directories(ps_core PUBLIC ${CORE_DIR})
# The core must not need libc: build it freestanding on the desktop too.
target_compile_options(ps_core PRIVATE -ffreestanding -fno-builtin -Wconversion -Wno-sign-conversion)

# LibRaw (optional): used only to decode a real NEF as a synthetic scene and for cross-checks.
find_package(PkgConfig)
if(PkgConfig_FOUND)
  pkg_check_modules(LIBRAW libraw)
endif()

file(GLOB Z7PS_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.c)
list(REMOVE_ITEM Z7PS_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/main.c)
add_library(z7ps STATIC ${Z7PS_SOURCES})
target_include_directories(z7ps PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src ${CORE_DIR})
target_include_directories(z7ps PRIVATE ${LEGACY_DIR})
target_link_libraries(z7ps PUBLIC ps_core m)
find_package(Threads REQUIRED)
target_link_libraries(z7ps PUBLIC Threads::Threads)
if(LIBRAW_FOUND)
  target_compile_definitions(z7ps PUBLIC Z7PS_HAVE_LIBRAW=1)
  target_include_directories(z7ps PRIVATE ${LIBRAW_INCLUDE_DIRS})
  target_link_directories(z7ps PUBLIC ${LIBRAW_LIBRARY_DIRS})
  target_link_libraries(z7ps PUBLIC ${LIBRAW_LIBRARIES})
endif()

if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/src/main.c)
  add_executable(z7ii-pixelshift src/main.c)
  target_link_libraries(z7ii-pixelshift PRIVATE z7ps)
endif()

enable_testing()
file(GLOB Z7PS_TESTS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_*.c)
foreach(t ${Z7PS_TESTS})
  get_filename_component(name ${t} NAME_WE)
  add_executable(${name} ${t})
  target_link_libraries(${name} PRIVATE z7ps)
  add_test(NAME ${name} COMMAND ${name} WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
  set_tests_properties(${name} PROPERTIES TIMEOUT 900)
endforeach()

# The generated lens table (core/ps_lens_db.h) must match its inputs. test_lens also gets a
# table generated from a made-up fixture (vignetting, TCA, distortion) in the build directory.
find_package(Python3 COMPONENTS Interpreter)
file(GLOB Z7PS_LENSFUN_XML CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/data/lensfun/*.xml)
if(Python3_Interpreter_FOUND)
  add_test(NAME lens_table_up_to_date
           COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen_lens_table.py --check
                   --lenses ${CMAKE_CURRENT_SOURCE_DIR}/data/lenses.json
                   --lensfun ${Z7PS_LENSFUN_XML}
                   --output ${CORE_DIR}/ps_lens_db.h)
  set(Z7PS_LENS_FIXTURE ${CMAKE_CURRENT_BINARY_DIR}/generated/ps_lens_fixture_db.h)
  add_custom_command(OUTPUT ${Z7PS_LENS_FIXTURE}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/generated
    COMMAND ${Python3_EXECUTABLE} -I ${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen_lens_table.py
            --lenses ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/lens_fixture.json
            --lensfun ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/lensfun_fixture.xml
            --symbol ps_lens_fixture_db --output ${Z7PS_LENS_FIXTURE}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen_lens_table.py
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/lens_fixture.json
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/lensfun_fixture.xml
    COMMENT "lens fixture table" VERBATIM)
  add_custom_target(lens_fixture DEPENDS ${Z7PS_LENS_FIXTURE})
  if(TARGET test_lens)
    add_dependencies(test_lens lens_fixture)
    target_include_directories(test_lens PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
    target_compile_definitions(test_lens PRIVATE Z7PS_HAVE_LENS_FIXTURE=1)
  endif()
endif()

# CLI smoke tests: small in-memory synthetic bursts through every core mode and the
# reference. --require ALG:PSNR:ALIGN_RMS:MTF50 (PSNR of the static part with --motion; every
# frame must be used). Floors sit about 3 dB under the observed PSNR (fast/adaptive/handheld/
# reference: 4f 51.7/48.5/48.5/33.6, 16f 50.8/49.1/49.1/34.5; static part with motion:
# adaptive/reference 4f 47.8/32.7, 16f 48.3/33.6). Alignment RMS 0.08 px (core) and 0.15 px
# (reference) against 0.01-0.09 observed.
if(TARGET z7ii-pixelshift)
  set(Z7PS_REQ_4 --require fast:48:0.08:0.33 --require adaptive:45:0.08:0.33
                 --require handheld:45:0.08:0.33 --require reference:30.5:0.15:0.33)
  set(Z7PS_REQ_4_motion --require adaptive:44.5:0.08:0.33 --require handheld:44.5:0.08:0.33
                        --require reference:29.5:0.15:0.33)
  set(Z7PS_REQ_16 --require fast:47.5:0.08:0.13 --require adaptive:46:0.08:0.16
                  --require handheld:46:0.08:0.16 --require reference:31.5:0.15:0.15)
  set(Z7PS_REQ_16_motion --require adaptive:45:0.08:0.16 --require handheld:45:0.08:0.16
                         --require reference:30.5:0.15:0.15)
  foreach(n 4 16)
    add_test(NAME smoke_eval_${n} COMMAND z7ii-pixelshift eval --small --frames ${n} --iso 100
             --algorithms fast,adaptive,handheld,reference --quiet ${Z7PS_REQ_${n}})
    add_test(NAME smoke_eval_${n}_motion COMMAND z7ii-pixelshift eval --small --frames ${n} --iso 100 --motion
             --algorithms fast,adaptive,handheld,reference --quiet ${Z7PS_REQ_${n}_motion})
    set_tests_properties(smoke_eval_${n} smoke_eval_${n}_motion PROPERTIES TIMEOUT 300)
  endforeach()
  # legacy needs the full Z 7II geometry: 4 in-memory frames, about 20 s and 1.4 GB of RAM
  add_test(NAME smoke_eval_legacy_full COMMAND z7ii-pixelshift eval --full --frames 4 --iso 100
           --algorithms legacy --quiet --require legacy:48.5:0.1:0.33)
  set_tests_properties(smoke_eval_legacy_full PROPERTIES TIMEOUT 600)
  add_test(NAME smoke_cli_usage COMMAND z7ii-pixelshift --help)
  add_test(NAME smoke_cli_licenses COMMAND z7ii-pixelshift licenses)
  set_tests_properties(smoke_cli_licenses PROPERTIES PASS_REGULAR_EXPRESSION "CC BY-SA 3.0.*Lensfun")
  add_test(NAME smoke_cli_lenscal_needs_input COMMAND z7ii-pixelshift lenscal --model X --focal 35)
  set_tests_properties(smoke_cli_lenscal_needs_input PROPERTIES WILL_FAIL TRUE)
  add_test(NAME smoke_cli_bad_option COMMAND z7ii-pixelshift merge --bogus)
  set_tests_properties(smoke_cli_bad_option PROPERTIES WILL_FAIL TRUE)
  # End to end from full-size NEF files (writes ~350 MB temporarily, deletes it): opt in.
  option(Z7PS_E2E "add the full-size NEF -> DNG end-to-end test" OFF)
  if(Z7PS_E2E)
    add_test(NAME e2e_small COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e_small.sh
             $<TARGET_FILE:z7ii-pixelshift>)
    set_tests_properties(e2e_small PROPERTIES TIMEOUT 1800)
  endif()
  # Real-data alignment regression on public CC0 pixel-shift raws of other cameras (needs
  # LibRaw; raw files from a local cache, downloaded only with Z7PS_REALDATA_DOWNLOAD=1;
  # exit 77 = skipped): opt in.
  option(Z7PS_REALDATA "add the real-data alignment regression (scripts/realdata_regression.sh)" OFF)
  if(Z7PS_REALDATA)
    add_test(NAME realdata_regression COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/scripts/realdata_regression.sh
             $<TARGET_FILE:z7ii-pixelshift>)
    set_tests_properties(realdata_regression PROPERTIES TIMEOUT 3600 SKIP_RETURN_CODE 77)
  endif()
endif()
