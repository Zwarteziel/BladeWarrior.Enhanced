#!/bin/sh
# Cross-compile Blade Warrior Enhanced for Windows (x86-64) with mingw-w64 + SDL3.
set -e
CC=${CC:-x86_64-w64-mingw32-gcc}
RC=${RC:-x86_64-w64-mingw32-windres}
SDL=${SDL:-/opt/sdl3-win}
C=core
. $C/core.sh   # CORE_INC, CORE_SRC, CORE_HEADLESS_SRC
GAME_SRC="src/game.c src/sound.c src/world.c src/journal.c src/music.c src/menu.c"
mkdir -p build/win
$RC -I src src/bwe.rc -O coff -o build/win/bwe_res.o
$CC -O2 -std=gnu11 -Wall -Wno-unused-function -Wno-misleading-indentation -Wno-parentheses -Wno-format-truncation \
  -I$SDL/include $CORE_INC -Isrc -o build/win/BladeWarrior-Enhanced.exe \
  $CORE_SRC $GAME_SRC build/win/bwe_res.o \
  $SDL/lib/libSDL3.a -lm -luser32 -lgdi32 -lwinmm -limm32 -lole32 -loleaut32 \
  -lversion -luuid -ladvapi32 -lsetupapi -lshell32 -ldinput8 -mwindows -static
x86_64-w64-mingw32-strip build/win/BladeWarrior-Enhanced.exe
echo "built build/win/BladeWarrior-Enhanced.exe"
# test runner without a window (Linux): build/headless <gamedir> <ms> <script> [loglevel] [args]
cc -O2 -std=gnu11 -w $CORE_INC -Isrc -o build/headless $CORE_HEADLESS_SRC $GAME_SRC -lm -lpthread && echo "built build/headless"
