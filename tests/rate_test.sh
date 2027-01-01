#!/bin/sh
cd "$(dirname "$0")/.."; FB=/home/claude/nokia/ffb/linux; FS=/home/claude/nokia/ffmpeg; X=arm-linux-gnueabi-; CF="-O2 -marm -march=armv6 -mtune=arm1136j-s -mfloat-abi=soft"
${X}gcc $CF -I$FB -I$FS -c codec/e72codec.c -o build/ec_linux.o
${X}g++ $CF -w -fpermissive -DYT_OWN_CONTAINERS -Itests/shim -Isym -Iui -Icore -Icodec -include tests/shim/net.h -include tests/shim/log.h tests/rate_test.cpp ${KP:-sym/kplayer.cpp} core/live.cpp core/mp4.cpp core/json.cpp build/ec_linux.o $FB/libavcodec/libavcodec.a $FB/libavutil/libavutil.a -static -Wl,--wrap=e72v_decode -Wl,--whole-archive -lpthread -Wl,--no-whole-archive -lm -o build/rate_test || exit 1
for a in "31 0" "26 150" "33 200" "12 300"; do for m in 1 0 2; do qemu-arm -cpu arm1136 build/rate_test ${V:-tmp/m_v.mp4} ${A:-tmp/m_a.mp4} $a $m 2>&1 | grep "^cost\|half frame" & done; wait; done
