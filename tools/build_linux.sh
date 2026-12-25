#!/usr/bin/env bash
set -euo pipefail

ROOT=/mnt/c/Users/iz2rp/.gemini/antigravity/scratch/micropolis-xbox360
BUILD=/root/micropolis360-linux-build
OUT="$ROOT/dist/MicropolisLinux_x64"
mkdir -p "$BUILD" "$ROOT/dist"

SDL_CFLAGS="$(pkg-config --cflags sdl2)"
SDL_LIBS="$(pkg-config --libs sdl2)"
CFLAGS="-O2 -DLINUX_BUILD=1 -I$ROOT/src -I$ROOT/engine $SDL_CFLAGS"
CXXFLAGS="$CFLAGS -std=c++17"
ENG_FLAGS="$CXXFLAGS -Wno-unused-parameter -Wno-sign-compare -Wno-unused-variable -Wno-unused-but-set-variable -Wno-deprecated-declarations -Wno-missing-field-initializers"
APP_FLAGS="$CXXFLAGS -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers"

echo "=== Compiling MicropolisEngine (Linux x64) ==="
ENG_OBJS=""
for f in "$ROOT"/engine/*.cpp; do
    base="$(basename "$f" .cpp)"
    obj="$BUILD/eng_${base}.o"
    ENG_OBJS="$ENG_OBJS $obj"
    if [ ! -f "$obj" ] || [ "$f" -nt "$obj" ]; then
        echo "  [ENG] $base.cpp"
        g++ $ENG_FLAGS -c "$f" -o "$obj"
    fi
done

echo "=== Compiling Micropolis Linux App (x64) ==="
APP_SRCS=(platform_linux app mesh_builder textures ui localization audio)
APP_OBJS=""
for base in "${APP_SRCS[@]}"; do
    f="$ROOT/src/${base}.cpp"
    obj="$BUILD/src_${base}.o"
    APP_OBJS="$APP_OBJS $obj"
    if [ ! -f "$obj" ] || [ "$f" -nt "$obj" ]; then
        echo "  [SRC] ${base}.cpp"
        g++ $APP_FLAGS -c "$f" -o "$obj"
    fi
done

if [ ! -f "$BUILD/linux_assets.o" ] || [ "$ROOT/src/linux_assets.S" -nt "$BUILD/linux_assets.o" ]; then
    echo "  [ASM] linux_assets.S"
    as -I"$ROOT" -o "$BUILD/linux_assets.o" "$ROOT/src/linux_assets.S"
fi

echo "=== Linking MicropolisLinux_x64 ==="
g++ -O2 $APP_OBJS "$BUILD/linux_assets.o" $ENG_OBJS $SDL_LIBS -lGL -lm -lpthread -o "$OUT"
chmod +x "$OUT"
ls -lh "$OUT"
echo "=== DONE: $OUT ==="
