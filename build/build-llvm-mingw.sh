#!/usr/bin/env bash
# Requires LLVM-MinGW x86_64-w64-mingw32-clang++ and windres on PATH.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
x86_64-w64-mingw32-windres -c 65001 -I src -I res src/app.rc -O coff -o build/res.o
x86_64-w64-mingw32-clang++ -Os -s -std=c++17 -Wall -Wextra -Werror -mwindows -municode \
  -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti -static \
  -Wl,--gc-sections -Isrc src/main.cpp src/text_transform.cpp src/rich_transform.cpp \
  build/res.o -o build/ClipReplace.exe -luser32 -lshell32 -lgdi32 -ladvapi32 -lgdiplus
sha256sum build/ClipReplace.exe
