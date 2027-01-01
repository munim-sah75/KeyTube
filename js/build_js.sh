#!/bin/sh
# Builds ktjs.o (QuickJS + ktjs.c) for Symbian. $QS: quickjs-ng source (tested with commit 2605c2a).
set -e
cd "$(dirname "$0")"
QS=${QS:-/home/claude/nokia/qjs/src}
O=../build/js; mkdir -p $O
P=arm-none-eabi-; CF="-marm -march=armv6 -mtune=arm1136j-s -mfloat-abi=soft -ffunction-sections -fdata-sections -fno-builtin-printf -D_GNU_SOURCE -DNDEBUG -DQUICKJS_NG_BUILD -DQJS_FREERTOS -Iport -I$QS"
${P}gcc -O2 $CF -Wall -c ktjs.c -o $O/ktjs1.o
${P}gcc -O2 $CF -w -fno-builtin -c shim.c -o $O/shim.o
${P}gcc -O2 $CF -w -c $QS/quickjs.c -o $O/quickjs.o
for f in libregexp libunicode dtoa; do ${P}gcc -Os $CF -w -c $QS/$f.c -o $O/$f.o; done
U=""; K=""; for s in open close run saved run_saved n error memory; do U="$U -u ktjs_$s"; K="$K --keep-global-symbol=ktjs_$s"; done
L=$(dirname $(${P}gcc -marm -march=armv6 -mfloat-abi=soft -print-file-name=libm.a)); G=$(${P}gcc -marm -march=armv6 -mfloat-abi=soft -print-libgcc-file-name)
${P}ld -r --gc-sections $U $O/ktjs1.o $O/shim.o $O/quickjs.o $O/libregexp.o $O/libunicode.o $O/dtoa.o --start-group $L/libm.a $L/libc.a $G --end-group -o $O/all1.o 2>&1 | grep -v "GNU-stack\|deprecated" || true
${P}ld -r -d -T ../codec/merge.ld $O/all1.o -o $O/all2.o
${P}objcopy $K --strip-debug --strip-unneeded $O/all2.o $O/all3.o
echo "undefined: $(${P}nm -u $O/all3.o | awk '{print $2}' | tr '\n' ' ')"; ${P}size $O/all3.o
python3 ../codec/eabi4.py $O/all3.o $O/ktjs.o
