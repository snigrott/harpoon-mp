#!/bin/bash
# Cross-builds the Windows game on macOS or Linux and collects it in a folder.
#   build.sh LLVM_MINGW QT_WINDOWS QT_HOST OUTPUT
# LLVM_MINGW: https://github.com/mstorsjo/llvm-mingw, QT_WINDOWS: the win64_llvm_mingw kit,
# QT_HOST: the same Qt version for this computer. harpoon-mp.iss then makes the installer.
set -euo pipefail
llvm=$1 qt=$2 host=$3 out=$4
here=$(cd "$(dirname "$0")" && pwd); root=$(cd "$here/../.." && pwd)
bin=$llvm/bin; pre=$bin/x86_64-w64-mingw32
mkdir -p "$out"
cat > "$out/toolchain.cmake" <<T
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)
set(CMAKE_C_COMPILER "$pre-clang")
set(CMAKE_CXX_COMPILER "$pre-clang++")
set(CMAKE_RC_COMPILER "$pre-windres")
set(CMAKE_FIND_ROOT_PATH "$llvm/x86_64-w64-mingw32" "$qt")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE BOTH)
T
cmake -S "$root" -B "$out/build" -G Ninja -DCMAKE_TOOLCHAIN_FILE="$out/toolchain.cmake" -DCMAKE_BUILD_TYPE=Release \
    -DQT_HOST_PATH="$host" -DCMAKE_PREFIX_PATH="$qt" -DHARPOON_DATA_DIR=.
cmake --build "$out/build" --target sim_server sim_client harpoon_database
stage=$out/stage
mkdir "$stage" # Must be new, so that nothing old gets in.
"$bin/llvm-objcopy" --strip-debug "$out/build/sim_server.exe" "$stage/sim_server.exe"
"$bin/llvm-objcopy" --strip-debug --subsystem windows "$out/build/sim_client.exe" "$stage/sim_client.exe" # No console window.
"$bin/llvm-objcopy" --strip-debug "$out/build/harpoon_database.exe" "$stage/harpoon_database.exe" # Keeps its console for its commands.
(cd "$here" && "$pre-windres" play.rc "$out/play.o")
"$pre-clang++" -std=c++20 -O2 -s -municode -mwindows -static "$here/play.cpp" "$out/play.o" -o "$stage/Play Harpoon MP.exe"
cp "$qt"/bin/Qt6{Core,Gui,Widgets}.dll "$llvm"/x86_64-w64-mingw32/bin/{libc++,libunwind}.dll "$stage"
mkdir "$stage/platforms" "$stage/styles" "$stage/imageformats"
cp "$qt/plugins/imageformats/qjpeg.dll" "$stage/imageformats" # GR-077: contact pictures.
cp "$qt/plugins/platforms/qwindows.dll" "$stage/platforms"
cp "$qt"/plugins/styles/*.dll "$stage/styles"
(cd "$root" && git archive HEAD assets maps database scenarios config rules docs README.md LICENSE.md CONTRIBUTING.md SOURCES.md) | tar -x -C "$stage"
cp "$here/THIRD-PARTY.txt" "$stage"
cp "$out/build/_deps/enet-src/LICENSE" "$stage/ENet-LICENSE.txt"
cp "$out/build/_deps/nlohmann_json-src/LICENSE.MIT" "$stage/nlohmann-json-LICENSE.txt"
cp "$out/build/_deps/miniaudio-src/LICENSE" "$stage/miniaudio-LICENSE.txt"
cp "$out/build/_deps/libwebp-src/COPYING" "$stage/libwebp-LICENSE.txt"
