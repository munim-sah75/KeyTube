#!/bin/sh
# Builds ktbn.o (HarfBuzz, stb_truetype, two Bangla fonts) for Symbian. $BS: folder with harfbuzz and stb.
set -e
cd "$(dirname "$0")"
BS=${BS:-/home/claude/nokia/bn}
O=../build/bn; mkdir -p $O
P=arm-none-eabi-; CF="-marm -march=armv6 -mtune=arm1136j-s -mfloat-abi=soft -ffunction-sections -fdata-sections -DNDEBUG"
${P}g++ -Os $CF -w -std=c++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics -DHB_TINY -DHB_NO_MT -DHB_NO_GETENV -c $BS/harfbuzz/src/harfbuzz.cc -o $O/hb.o
${P}gcc -O2 $CF -w -I$BS/harfbuzz/src -I$BS/stb -c ktbn.c -o $O/ktbn1.o
${P}gcc $CF -c fonts.S -o $O/fonts.o
${P}gcc -O2 $CF -w -fno-builtin -c ../codec/shim.c -o $O/shim.o
L=$(dirname $(${P}gcc -marm -march=armv6 -mfloat-abi=soft -print-file-name=libm.a)); G=$(${P}gcc -marm -march=armv6 -mfloat-abi=soft -print-libgcc-file-name)
${P}ld -r --force-group-allocation --gc-sections -u ktbn_word $O/ktbn1.o $O/shim.o $O/fonts.o $O/hb.o --start-group $L/libm.a $L/libc.a $G --end-group -o $O/all1.o 2>&1 | grep -v "GNU-stack\|deprecated" || true
${P}readelf -SW $O/all1.o | grep -E "init_array|ctors" && { echo "static constructors: not supported"; exit 1; }
${P}ld -r --force-group-allocation -d -T ../codec/merge.ld $O/all1.o -o $O/all2.o
${P}objcopy --keep-global-symbol=ktbn_word --strip-debug --strip-unneeded $O/all2.o $O/all3.o
echo "undefined: $(${P}nm -u $O/all3.o | awk '{print $2}' | tr '\n' ' ')"; ${P}size $O/all3.o
python3 ../codec/eabi4.py $O/all3.o $O/ktbn.o
