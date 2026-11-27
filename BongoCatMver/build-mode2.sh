#!/usr/bin/env bash
# Build Bongo Cat Mver without Live2D (mode 1 "standard" + mode 2 "keyboard").
# Requires MSYS2 UCRT64 with: pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-sfml  (SFML 2.x, not 3)
# Output: build/BongoCatMver.exe plus DLLs, assets and a config.json set to mode 2.
set -euo pipefail
export PATH=/c/msys64/ucrt64/bin:/c/msys64/usr/bin:$PATH
cd "$(dirname "$0")"

FLAGS="-std=c++17 -O2 -finput-charset=GBK -fexec-charset=GBK -DCAT_NO_LIVE2D -DUNICODE -D_UNICODE -Iinclude -w"
SRCS="src/main.cpp src/data.cpp src/catfunc.cpp src/jsoncpp.cpp src/mode/mode1_standard.cpp src/mode/mode2_keyboard.cpp"

mkdir -p build/obj
for s in $SRCS; do
  o="build/obj/$(basename "${s%.cpp}").o"
  [ "$o" -nt "$s" ] || { echo "CC $s"; g++ $FLAGS -c "$s" -o "$o"; }
done

echo "LD build/BongoCatMver.exe"
g++ build/obj/*.o -o build/BongoCatMver.exe -mwindows \
  -lsfml-graphics -lsfml-audio -lsfml-window -lsfml-system \
  -ldinput8 -ldxguid -ldwmapi -lgdi32 -luser32 -lole32

for d in $(ldd build/BongoCatMver.exe | awk '$3 ~ /^\/ucrt64/ {print $3}'); do cp -u "/c/msys64$d" build/; done
cp -ru img Resources build/
[ -f build/config.json ] || printf '{\r\n    "mode": 2\r\n}\r\n' > build/config.json
echo "Done: build/BongoCatMver.exe"
