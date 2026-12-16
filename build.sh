#!/usr/bin/env bash
# Build the static Linux executable from a local retail disc or extracted XBE.
set -euo pipefail
cd -- "$(dirname -- "${BASH_SOURCE[0]}")"
build=build/native
jobs="${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
mkdir -p "$build" config
if [[ ! -f assets/default.xbe ]]; then
    if [[ ! -f 'assets/Crimson Sea.iso' ]]; then
        echo 'Provide assets/Crimson Sea.iso or assets/default.xbe.' >&2
        exit 1
    fi
    clang++ -std=c++23 -O2 -Isdk/cross/runtime tools/disc.cpp \
        sdk/cross/runtime/kernel/disc.cpp -o "$build/crimson-disc"
    "$build/crimson-disc" 'assets/Crimson Sea.iso' assets/default.xbe
fi

configure=(cmake -S . -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
    -DXBE_SHADER_BACKEND=glslang -DCRIMSON_PORTABLE_ONLY=OFF)
if [[ ! -f config/game.toml || ! -f xdk/5120/signatures.toml ]]; then
    "${configure[@]}" -DCRIMSON_TOOLS_ONLY=ON
    cmake --build "$build" --target xbe_symbols xbe_recomp --parallel "$jobs"
    python3 tools/validate_xdk5120.py --tools "$build"
    if [[ ! -f config/game.toml ]]; then
        cp build/metadata/game.toml config/game.toml
    fi
fi
"${configure[@]}" -DCRIMSON_TOOLS_ONLY=OFF
cmake --build "$build" --target CrimsonSea --parallel "$jobs"

mkdir -p out
if [[ ! -e out/assets && ! -L out/assets ]]; then
    ln -s ../assets out/assets
fi
cmake -E copy_directory icons out/icons
install -m 755 "$build/CrimsonSea" out/CrimsonSea.new
mv -f out/CrimsonSea.new out/CrimsonSea
