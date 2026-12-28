cmake_minimum_required(VERSION 3.20)
project(zt_port CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(SDL3 REQUIRED CONFIG)
find_package(Threads REQUIRED)

file(GLOB ZT_GAME_SOURCES CONFIGURE_DEPENDS src/game/*.cpp)
add_executable(zt
  src/main.cpp
  src/host.cpp
  src/assets.cpp
  src/audio.cpp
  src/music.cpp
  src/mt32.cpp
  src/sc55.cpp
  src/midi_song.cpp
  src/ymfm/ymfm_opn.cpp
  src/ymfm/ymfm_adpcm.cpp
  src/ymfm/ymfm_ssg.cpp
  src/input.cpp
  src/md/gems.cpp
  ${ZT_GAME_SOURCES}
)
target_compile_options(zt PRIVATE -Wall -Wextra)
set_source_files_properties(src/audio.cpp src/music.cpp src/ymfm/ymfm_opn.cpp src/ymfm/ymfm_adpcm.cpp
  src/ymfm/ymfm_ssg.cpp PROPERTIES COMPILE_OPTIONS -Wno-unused-parameter)
target_link_libraries(zt PRIVATE SDL3::SDL3 Threads::Threads)

# MT-32 style music and effects, if Munt's library is installed (macOS:
# brew install mt32emu). The CM-32L ROMs go in mt32/ and are not part of this.
option(ZT_MT32 "MT-32 sound through libmt32emu" ON)
if(ZT_MT32 AND NOT CMAKE_CROSSCOMPILING)
  find_library(MT32EMU_LIBRARY mt32emu)
  find_path(MT32EMU_INCLUDE mt32emu/mt32emu.h)
  if(MT32EMU_LIBRARY AND MT32EMU_INCLUDE)
    target_compile_definitions(zt PRIVATE ZT_MT32)
    target_include_directories(zt PRIVATE ${MT32EMU_INCLUDE})
    target_link_libraries(zt PRIVATE ${MT32EMU_LIBRARY})
  endif()
endif()

# SC-55 music and effects, if the Nuked-SC55 emulator has been fetched
# (tools/fetch_sc55.sh; GPL, so the program then is too). Its SC-55mk2 ROMs go
# in sc55/ and are not part of this.
option(ZT_SC55 "SC-55 sound through Nuked-SC55" ON)
set(NUKED ${CMAKE_CURRENT_SOURCE_DIR}/third_party/nuked-sc55/src)
if(ZT_SC55 AND NOT CMAKE_CROSSCOMPILING AND EXISTS ${NUKED}/mcu.cpp)
  add_library(sc55core STATIC
    src/sc55/core.cpp
    ${NUKED}/mcu.cpp
    ${NUKED}/mcu_interrupt.cpp
    ${NUKED}/mcu_opcodes.cpp
    ${NUKED}/mcu_timer.cpp
    ${NUKED}/pcm.cpp
    ${NUKED}/submcu.cpp
    ${NUKED}/utils/files.cpp
  )
  # The shim stands in for SDL2: only the emulation core is used.
  target_include_directories(sc55core PRIVATE src/sc55/shim ${NUKED})
  target_compile_options(sc55core PRIVATE -w)
  # Its main() is never run, and core.cpp takes the samples instead.
  set_source_files_properties(${NUKED}/mcu.cpp PROPERTIES COMPILE_DEFINITIONS
    "main=sc55_unused_main;MCU_PostSample=sc55_unused_post_sample")
  target_compile_definitions(zt PRIVATE ZT_SC55)
  target_link_libraries(zt PRIVATE sc55core)
endif()

# Rebuilds the upscaled sheets in data/hd (make hd).
add_executable(upscale EXCLUDE_FROM_ALL tools/upscale.cpp)
target_link_libraries(upscale PRIVATE SDL3::SDL3)
if(WIN32)
  # No console window; no MinGW runtime DLLs to ship; no debug info from the
  # static MinGW libraries.
  set_target_properties(zt PROPERTIES WIN32_EXECUTABLE TRUE)
  target_link_options(zt PRIVATE -static -s)
endif()
set_target_properties(zt PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
