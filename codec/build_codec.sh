#!/bin/sh
# Builds e72codec.o for Symbian (GCCE 3.4.3 link) from the FFmpeg build in $FB.
set -e
cd "$(dirname "$0")"
FB=${FB:-/home/claude/nokia/ffb/sym}; FS=${FS:-/home/claude/nokia/ffmpeg}
O=../build/codec; mkdir -p $O
P=arm-none-eabi-; CF="-O2 -marm -march=armv6 -mtune=arm1136j-s -mfloat-abi=soft -ffunction-sections -fdata-sections -fno-builtin"
${P}gcc $CF -O3 -I$FB -I$FS -c e72codec.c -o $O/ec.o
${P}gcc $CF -w -c shim.c -o $O/shim.o
SY="e72v_open e72v_close e72v_flush e72v_speed e72v_decode e72a_open e72a_close e72a_flush e72a_decode e72_blit16 e72_blit32"
U=""; K=""; for s in $SY; do U="$U -u $s"; K="$K --keep-global-symbol=$s"; done
L=$(dirname $(${P}gcc -marm -march=armv6 -mfloat-abi=soft -print-file-name=libm.a)); G=$(${P}gcc -marm -march=armv6 -mfloat-abi=soft -print-libgcc-file-name)
cat > $O/merge.ld <<'L'
SECTIONS {
 .text 0 : { *(.text .text.* .glue_7 .glue_7t .vfp11_veneer .v4_bx) }
 .rodata 0 : { *(.rodata .rodata.* .constdata) }
 .data 0 : { *(.data .data.*) }
 .bss 0 : { *(.bss .bss.* COMMON) }
 /DISCARD/ : { *(.comment .note* .ARM.* .debug* .eh_frame* .iplt .rel.iplt .igot*) }
}
L
${P}ld -r --gc-sections $U $O/ec.o $O/shim.o --start-group $FB/libavcodec/libavcodec.a $FB/libavutil/libavutil.a $L/libm.a $L/libc.a $G --end-group -o $O/all1.o 2>&1 | grep -v "GNU-stack\|deprecated" || true
${P}ld -r -d -T $O/merge.ld $O/all1.o -o $O/all2.o
${P}objcopy $K --strip-debug --strip-unneeded $O/all2.o $O/all3.o
echo "undefined: $(${P}nm -u $O/all3.o | awk '{print $2}' | tr '\n' ' ')"; ${P}size $O/all3.o; ${P}readelf -SW $O/all3.o | grep -E "\.[a-z]"
python3 eabi4.py $O/all3.o $O/e72codec.o
