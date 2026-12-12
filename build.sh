#!/bin/bash
# build.sh - mingw-w64 交叉编译（Linux 上构建 Windows x64 exe）
set -e
cd "$(dirname "$0")"
mkdir -p build

# mfplay 的导入库 mingw 不自带，用 mfplay.def 现场生成（只需一次，之后复用）
if [ ! -f libmfplay.a ]; then
    x86_64-w64-mingw32-dlltool -d mfplay.def -l libmfplay.a -k
fi

python3 gen_icon.py
x86_64-w64-mingw32-windres src/resource.rc -O coff -o build/resource.o
x86_64-w64-mingw32-g++ -std=c++17 -O2 -s -static -municode -mwindows -Iwininc \
    src/main.cpp src/player.cpp src/wallpaper.cpp src/monitor.cpp \
    src/settings.cpp src/shellreg.cpp src/history.cpp src/ui.cpp build/resource.o \
    -o build/FeiJiPaper.exe \
    -L. -lmfplat -lmfplay -lole32 -loleaut32 -luuid \
    -luser32 -lgdi32 -lshell32 -lshlwapi -ladvapi32 -ldwmapi -lcomdlg32 -lcomctl32
ls -la build/FeiJiPaper.exe