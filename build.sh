#!/bin/sh
# Builds Themora.3dsx and Themora.cia (themes, splashes and badges from Themezer and Theme Plaza).
# (A plain script instead of the devkitPro template Makefile, because make breaks on the space in "3ds Ports".)
#   ./build.sh            -> .3dsx + .cia
#   ./build.sh 3dsx       -> .3dsx only (quicker while developing)
#   ./build.sh test       -> test build: "-test" version, CIA version 0.0.1, updates to the latest release
set -e
cd "$(dirname "$0")"

DKP="${DEVKITPRO:-/opt/devkitpro}"
[ -d "$DKP/libctru" ] || DKP=/c/devkitPro
CC="$DKP/devkitARM/bin/arm-none-eabi-gcc"
MAKEROM="${MAKEROM:-/e/AI/claude/3dsDoom/tools/makerom/makerom.exe}"
BANNERTOOL="${BANNERTOOL:-/e/AI/claude/3dsDoom/tools/bannertool/windows-x86_64/bannertool.exe}"
NAME=Themora
TITLE="Themora"
DESC="Theme downloader: Themezer & Theme Plaza"
RSF=cia/app.rsf
BANNER3D=cia/banner.cgfx
mkdir -p build
TESTDEF=""
if [ "$1" = "test" ]; then TESTDEF="-DTEST_BUILD"; fi
mkdir -p build cia romfs

# Libraries: devkitPro packages 3ds-curl 3ds-mbedtls 3ds-jansson 3ds-libjpeg-turbo 3ds-libpng 3ds-zlib
#            3ds-minizip (badge zips) 3ds-libvorbisidec 3ds-libogg (BGM previews)
PL="$DKP/portlibs/3ds"
ARCH="-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft"
"$CC" $ARCH -O2 -Wall -Wno-format-truncation -mword-relocations -ffunction-sections -D__3DS__ \
	-I"$DKP/libctru/include" -I"$PL/include" -DCURL_STATICLIB -DPLAZA=1 $TESTDEF source/*.c \
	-specs=3dsx.specs -Wl,--gc-sections -L"$PL/lib" -L"$DKP/libctru/lib" \
	-lcitro2d -lcitro3d -lcurl -lmbedtls -lmbedx509 -lmbedcrypto -ljansson -lturbojpeg -lpng16 \
	-lminizip -lvorbisidec -logg -lz -lctru -lm \
	-o build/$NAME.elf

"$BANNERTOOL" makesmdh -s "$TITLE" -l "$DESC" -p "Homebrew" \
	-i assets/icon.png -o cia/icon.smdh
"$DKP/tools/bin/3dsxtool" build/$NAME.elf $NAME.3dsx --smdh=cia/icon.smdh --romfs=romfs
[ "$1" = "3dsx" ] && { echo "Built $NAME.3dsx"; exit 0; }

# animated 3D banner from tools/gen_banner_3ds.py (needs Blender), else the flat banner.png
if [ -f "$BANNER3D" ]; then BANNER_PIC="-ci $BANNER3D"; else BANNER_PIC="-i assets/banner.png"; fi
"$BANNERTOOL" makebanner $BANNER_PIC -a assets/banner.wav -o cia/banner.bnr
# title version = major<<10 | minor<<4 | micro, from source/version.h (this makerom ignores
# -minor, so tools/set_cia_version.py writes it in afterwards; the 3DS refuses an update that
# is not higher)
VER=$(grep -o "APP_VERSION_BASE \"[0-9.]*" source/version.h | grep -o "[0-9][0-9.]*")
if [ -n "$TESTDEF" ]; then VER=0.0.1; fi
IFS=. read VMAJ VMIN VMIC <<< "$VER"
TITLE_VER=$(( (VMAJ << 10) | (VMIN << 4) | VMIC ))
"$MAKEROM" -f cia -o $NAME.cia -elf build/$NAME.elf -rsf $RSF \
	-icon cia/icon.smdh -banner cia/banner.bnr -exefslogo -target t -ver $TITLE_VER
python -I tools/set_cia_version.py $NAME.cia "$VER" || exit 1

echo "Built $NAME.cia and $NAME.3dsx"
