#!/usr/bin/env bash
set -euo pipefail

export PSPDEV=/root/pspdev
export PATH="$PSPDEV/bin:$PATH"

ROOT=/mnt/c/Users/iz2rp/.gemini/antigravity/scratch/micropolis-xbox360
BUILD=/root/micropolis360-psp-build
OUT_DIR="$ROOT/dist/psp/PSP/GAME/MICROPOLIS360"
mkdir -p "$BUILD" "$OUT_DIR"

PSPSDK="$(psp-config --pspsdk-path)"
CFLAGS="-O2 -G0 -DPSP_BUILD=1 -D__PSP__ -I$PSPSDK/include -I$ROOT/src -I$ROOT/engine"
CXXFLAGS="$CFLAGS -std=c++17 -fno-exceptions -fno-rtti"
ENG_FLAGS="$CXXFLAGS -Wno-unused-parameter -Wno-sign-compare -Wno-unused-variable -Wno-unused-but-set-variable -Wno-deprecated-declarations -Wno-missing-field-initializers"
APP_FLAGS="$CXXFLAGS -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers"

echo "=== Compiling MicropolisEngine (PSP) ==="
ENG_OBJS=""
for f in "$ROOT"/engine/*.cpp; do
    base="$(basename "$f" .cpp)"
    obj="$BUILD/eng_${base}.o"
    ENG_OBJS="$ENG_OBJS $obj"
    if [ ! -f "$obj" ] || [ "$f" -nt "$obj" ]; then
        echo "  [ENG] $base.cpp"
        psp-g++ $ENG_FLAGS -c "$f" -o "$obj"
    fi
done

echo "=== Compiling Micropolis 360 App (PSP) ==="
APP_SRCS=(platform_psp app mesh_builder textures ui localization audio model_library)
APP_OBJS=""
HDR_DEPS=0
for h in "$ROOT/src/app.h" "$ROOT/src/ui.h" "$ROOT/src/generated/psp/psp_font_512.h"; do
    if [ -f "$BUILD/src_platform_psp.o" ] && [ "$h" -nt "$BUILD/src_platform_psp.o" ]; then HDR_DEPS=1; fi
    if [ -f "$BUILD/src_ui.o" ] && [ "$h" -nt "$BUILD/src_ui.o" ]; then HDR_DEPS=1; fi
done
for base in "${APP_SRCS[@]}"; do
    f="$ROOT/src/${base}.cpp"
    obj="$BUILD/src_${base}.o"
    APP_OBJS="$APP_OBJS $obj"
    if [ "$HDR_DEPS" -eq 1 ] && { [ "$base" = "platform_psp" ] || [ "$base" = "ui" ] || [ "$base" = "app" ]; }; then
        rm -f "$obj"
    fi
    if [ ! -f "$obj" ] || [ "$f" -nt "$obj" ]; then
        echo "  [SRC] ${base}.cpp"
        psp-g++ $APP_FLAGS -c "$f" -o "$obj"
    fi
done

if [ ! -f "$BUILD/psp_assets.o" ] || [ "$ROOT/src/psp_assets.S" -nt "$BUILD/psp_assets.o" ]; then
    echo "  [ASM] psp_assets.S"
    psp-as -I"$ROOT" -o "$BUILD/psp_assets.o" "$ROOT/src/psp_assets.S"
fi

echo "=== Linking PRX ELF ==="
psp-gcc -O2 -G0 -L"$PSPDEV/psp/lib" -L"$PSPSDK/lib" -specs="$PSPSDK/lib/prxspecs" \
    -Wl,-q,-T"$PSPSDK/lib/linkfile.prx",-zmax-page-size=128 \
    $APP_OBJS "$BUILD/psp_assets.o" $ENG_OBJS "$PSPSDK/lib/prxexports.o" \
    -lstdc++ -lpspgum -lpspgu -lpspaudio -lpsppower -lpspdisplay -lpspge -lpspctrl \
    -o "$BUILD/micropolis360.elf"

echo "=== Memory footprint (psp-size) ==="
psp-size "$BUILD/micropolis360.elf"

echo "=== Building PARAM.SFO & EBOOT.PBP ==="
psp-fixup-imports "$BUILD/micropolis360.elf"
psp-prxgen "$BUILD/micropolis360.elf" "$BUILD/micropolis360.prx"
mksfoex -d MEMSIZE=1 "Micropolis 360" "$BUILD/PARAM.SFO"
pack-pbp "$BUILD/EBOOT.PBP" "$BUILD/PARAM.SFO" \
    "$ROOT/src/generated/psp/ICON0.PNG" NULL NULL \
    "$ROOT/src/generated/psp/PIC1.PNG" NULL \
    "$BUILD/micropolis360.prx" NULL

cp "$BUILD/EBOOT.PBP" "$OUT_DIR/EBOOT.PBP"
ls -lh "$OUT_DIR/EBOOT.PBP"
head -c 4 "$OUT_DIR/EBOOT.PBP" | od -An -tx1
echo "=== DONE: $OUT_DIR/EBOOT.PBP ==="

echo "=== Building Bootable PSP UMD ISO ==="
ISO_ROOT="$BUILD/iso_root"
ISO_DIR="$ROOT/dist/psp/ISO"
rm -rf "$ISO_ROOT"
mkdir -p "$ISO_ROOT/PSP_GAME/SYSDIR" "$ISO_ROOT/PSP_GAME/USRDIR" "$ISO_DIR"

printf 'MICR-00360|0000000000000001|0001|G' > "$ISO_ROOT/UMD_DATA.BIN"
mksfoex \
    -s CATEGORY=UG \
    -s DISC_ID=MICR00360 \
    -s DISC_VERSION=1.00 \
    -s PSP_SYSTEM_VER=3.90 \
    -d BOOTABLE=1 \
    -d DISC_NUMBER=1 \
    -d DISC_TOTAL=1 \
    -d MEMSIZE=1 \
    -d PARENTAL_LEVEL=1 \
    -d REGION=32768 \
    "Micropolis 360" "$ISO_ROOT/PSP_GAME/PARAM.SFO"
cp "$ROOT/src/generated/psp/ICON0.PNG" "$ISO_ROOT/PSP_GAME/ICON0.PNG"
cp "$ROOT/src/generated/psp/PIC1.PNG"  "$ISO_ROOT/PSP_GAME/PIC1.PNG"
cp "$BUILD/micropolis360.prx" "$ISO_ROOT/PSP_GAME/SYSDIR/BOOT.BIN"
cp "$BUILD/micropolis360.prx" "$ISO_ROOT/PSP_GAME/SYSDIR/EBOOT.BIN"

rm -f "$ISO_DIR/Micropolis360.iso"
mkisofs -iso-level 4 -xa -N -d \
    -V "MICR00360" -sysid "PSP GAME" -A "PSP GAME" -publisher "MICROPOLIS" \
    -o "$ISO_DIR/Micropolis360.iso" "$ISO_ROOT"
ls -lh "$ISO_DIR/Micropolis360.iso"
echo "ISO bytes: $(stat -c%s "$ISO_DIR/Micropolis360.iso") (mod 2048 = $(($(stat -c%s "$ISO_DIR/Micropolis360.iso") % 2048)))"
echo "=== DONE: $ISO_DIR/Micropolis360.iso ==="
