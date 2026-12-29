#!/usr/bin/env bash
# ClipReplace v1.8.3 交叉编译脚本（Linux + MinGW-w64 GCC 13）
# 依赖：apt-get install g++-mingw-w64-x86-64
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build

echo "== [1/3] 编译图标、对话框、版本信息与清单资源"
x86_64-w64-mingw32-windres -c 65001 -I src -I res src/app.rc -O coff -o build/res.o

echo "== [2/3] 编译 ClipReplace.exe"
x86_64-w64-mingw32-g++ -Os -s -std=c++17 -Wall -Wextra -mwindows -municode \
  -ffunction-sections -fdata-sections -fno-exceptions -fno-rtti \
  -static -static-libgcc -static-libstdc++ \
  -Wl,--gc-sections \
  -Isrc src/main.cpp src/text_transform.cpp src/rich_transform.cpp build/res.o \
  -o build/ClipReplace.exe \
  -luser32 -lshell32 -lgdi32 -ladvapi32 -lgdiplus

echo "== [3/3] 结果"
ls -l build/ClipReplace.exe
sha256sum build/ClipReplace.exe

echo "== 导入表"
/usr/lib/llvm-18/bin/llvm-readobj --coff-imports build/ClipReplace.exe 2>/dev/null | grep "Name:" | sort -u || true
