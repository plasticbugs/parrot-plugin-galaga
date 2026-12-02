# Galaga: Namco's Galaga (1981) on the ColecoVision, from your own MAME set.
#
#   cmake -B build -G Ninja -DPICO_SDK_PATH=$HOME/pico-sdk
#   ninja -C build                     -> build/GALAGA.CVP
#
# On the card: the .CVP in /PLUGINS/ARCADE, and your MAME set "galaga"
# (galaga.zip, MAME 0.288's, with 51xx.bin and 54xx.bin) in /GALAGA.
cmake_minimum_required(VERSION 3.13)
include(cmake/parrotcart.cmake)
project(galaga C CXX ASM)
parrotcart_init()

# The same source makes the same file, whenever and wherever it's built (your
# Mac today, GitHub's release build tomorrow): __DATE__ and __TIME__ come from
# SOURCE_DATE_EPOCH, fixed here (2026-11-28).
set(BUILD_EPOCH 1795824000)
set(CMAKE_C_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${BUILD_EPOCH})
set(CMAKE_CXX_COMPILER_LAUNCHER ${CMAKE_COMMAND} -E env SOURCE_DATE_EPOCH=${BUILD_EPOCH})

add_executable(galaga src/main.c src/play.c src/gg.c src/ggsnd.c src/ggvid.c src/ggroms.c)
target_sources(galaga PRIVATE
    ${PARROTCART_DIR}/lib/arcade/arclist.c ${PARROTCART_DIR}/lib/arcade/arcdac.c
    ${PARROTCART_DIR}/lib/arcade/arcscreen.c ${PARROTCART_DIR}/lib/arcade/arcroms.c
    ${PARROTCART_DIR}/lib/wsg/wsg.c ${PARROTCART_DIR}/lib/resnet/resnet.c
    ${PARROTCART_DIR}/lib/dips/dips.c ${PARROTCART_DIR}/lib/dips/dipscard.c
    ${PARROTCART_SDK}/sdk/swzip.c)
target_include_directories(galaga PRIVATE src)
# no Z80 trace hook on the cart (the Mac's tests use it)
target_compile_definitions(galaga PRIVATE Z80_NO_TRACE=1)
# the board and the picture as an emulator's files are built (porting.md,
# "Memory and the build"); the start-up and the card's code small
set_source_files_properties(src/gg.c src/ggsnd.c src/ggvid.c src/play.c ${PARROTCART_DIR}/lib/wsg/wsg.c
    ${PARROTCART_DIR}/lib/arcade/arcscreen.c ${PARROTCART_DIR}/lib/arcade/arcdac.c ${PARROTCART_DIR}/lib/arcade/arclist.c
    PROPERTIES COMPILE_OPTIONS "-O3;-fno-data-sections")
set_source_files_properties(src/main.c src/ggroms.c ${PARROTCART_DIR}/lib/resnet/resnet.c
    ${PARROTCART_DIR}/lib/arcade/arcroms.c ${PARROTCART_SDK}/sdk/swzip.c
    PROPERTIES COMPILE_OPTIONS "-Os")
# lists back to back, with samples (lib/arcade)
parrotcart_frames(galaga BACK_TO_BACK)

# The features (docs/features.md): USB pads, and the card for the ROMs
cvcart_features(galaga PADS CARD)
# The USB code at -Os, as the kit builds it now (its CVUSB_OPTIMIZE): only
# core 0 runs it, from a 1 ms timer, and at -O3 it took the RAM the
# settings page needs.
file(GLOB_RECURSE usb_os ${PICO_TINYUSB_PATH}/src/*.c)
foreach(f cvpad.c swpro.c hidpad.c xinput.c cvusb.c)
    list(APPEND usb_os ${PARROTCART_SDK}/sdk/${f})
endforeach()
set_property(SOURCE ${usb_os} APPEND PROPERTY COMPILE_OPTIONS -Os)
# and the card's file system small too, with the code that makes the
# settings page's file (lib/dips): it runs at the start and when a setting
# is saved
set_property(SOURCE ${PARROTCART_SDK}/sdplayer/fsro.c APPEND PROPERTY COMPILE_OPTIONS -Os)

# The plugin (docs/plugin-rules.md): the ID is yours for good; the version
# is the release's tag without its v.
cvcart_plugin(galaga ID parrotcart.galaga NAME "Galaga" VERSION 0.1.7 BY "Parrot Cart"
              ICON src/icon.txt README CART-README.md FILE GALAGA.CVP
              NEEDS /ARCADE/galaga.zip USES dips)
