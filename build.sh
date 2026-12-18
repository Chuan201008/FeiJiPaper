#!/bin/bash
# build.sh - mingw-w64 交叉编译（Linux 上构建 Windows x64 exe）
set -e
cd "$(dirname "$0")"
mkdir -p build/obj

# mfplay 的导入库 mingw 不自带，用 mfplay.def 现场生成（只需一次，之后复用）
if [ ! -f libmfplay.a ]; then
    x86_64-w64-mingw32-dlltool -d mfplay.def -l libmfplay.a -k
fi

python3 gen_icon.py
x86_64-w64-mingw32-windres src/resource.rc -O coff -o build/resource.o

CXX=x86_64-w64-mingw32-g++
SRCS="src/main.cpp src/player.cpp src/wallpaper.cpp src/monitor.cpp \
 src/settings.cpp src/shellreg.cpp src/history.cpp src/ui.cpp \
 src/mpkg/archive.cpp src/mpkg/lz4.cpp src/mpkg/tex.cpp src/mpkg/json.cpp \
 src/mpkg/scene.cpp src/mpkg/cache.cpp src/mpkg/render.cpp src/mpkg/host.cpp \
 src/mpkg/vscene.cpp src/mpkg/weather.cpp src/mpkg/etc2.cpp src/mpkg/transcode.cpp"

if [ -n "$FULL" ]; then rm -f build/obj/*.o; fi
OBJS=""
for s in $SRCS; do
  o="build/obj/$(basename $s .cpp).o"
  OBJS="$OBJS $o"
  if [ "$s" -nt "$o" ] || [ -n "$FULL" ]; then
    echo "CXX $s"
    $CXX -std=c++17 -O2 -municode -Iwininc -c $s -o $o
  fi
done

echo "LINK FeiJiPaper.exe"
$CXX -s -static -municode -mwindows $OBJS build/resource.o \
    -o build/FeiJiPaper.exe \
    -L. -lmfplat -lmfplay -lmfreadwrite -lmfuuid -lole32 -loleaut32 -luuid \
    -luser32 -lgdi32 -lshell32 -lshlwapi -ladvapi32 -ldwmapi -lcomdlg32 -lcomctl32 \
    -ld3d11 -ldxgi -lwinhttp
ls -la build/FeiJiPaper.exe
