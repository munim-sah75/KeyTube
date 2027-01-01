#!/bin/sh
# Builds KeyTube: dist/KeyTube-<version>.sis   (S60 3rd FP2 SDK + GCCE, see README.md)
set -e
cd "$(dirname "$0")"
TCK=${TCK:-/home/claude/nokia/symbian-s60v3-toolchain}
export EPOCROOT=$TCK/s60_32/ PATH=$TCK/gnupoc-bin:$TCK/csl-gcc/bin:$PATH
VERSION=$(sed -n 's/.*KT_VERSION "\([0-9.]*\)".*/\1/p' ui/version.h)
[ -f build/codec/e72codec.o ] || sh codec/build_codec.sh
arm-none-symbianelf-ar rcs ${EPOCROOT}epoc32/release/armv5/urel/e72codec.lib build/codec/e72codec.o 2>/dev/null
[ -f build/js/ktjs.o ] || sh js/build_js.sh
arm-none-symbianelf-ar rcs ${EPOCROOT}epoc32/release/armv5/urel/ktjs.lib build/js/ktjs.o 2>/dev/null
[ -f build/bn/ktbn.o ] || sh bn/build_bn.sh
arm-none-symbianelf-ar rcs ${EPOCROOT}epoc32/release/armv5/urel/ktbn.lib build/bn/ktbn.o 2>/dev/null
B=build/fp2; mkdir -p $B/out $B/codec
cp -r group sym core ui data $B/; mkdir -p $B/js $B/bn; cp bn/ktbn.h $B/bn/; cp js/ktjs.h $B/js/; cp codec/e72codec.h $B/codec/
EXE=${EPOCROOT}epoc32/release/gcce/urel/keytube.exe
touch build/stamp
(cd $B/group && bldmake bldfiles && abld build -k gcce urel) > build/build.log 2>&1 || true
if [ ! "$EXE" -nt build/stamp ]; then grep -vE "preload" build/build.log | grep -E "error|Error|undefined|\*\*\*" | head -${ERRS:-40}; echo "BUILD FAILED"; exit 1; fi
z=${EPOCROOT}epoc32/data/z
$TCK/csl-gcc/bin/mifconv $B/out/keytube_icon.mif /c32 gfx/keytube.svg > build/mif.log 2>&1 || { cat build/mif.log; exit 1; }
cp $EXE $z/resource/apps/keytube.rsc $z/private/10003a3f/import/apps/keytube_reg.rsc $B/out/
ls -la $B/out
sh pack.sh "$VERSION"
