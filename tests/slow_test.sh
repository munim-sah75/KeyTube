#!/bin/sh
# slow_test: the player with a picture decoder that is too slow (COST ms per picture)
cd "$(dirname "$0")/.."; FB=/home/claude/nokia/ffb/linux; FS=/home/claude/nokia/ffmpeg; X=arm-linux-gnueabi-; CF="-O2 -marm -march=armv6 -mtune=arm1136j-s -mfloat-abi=soft"
${X}gcc $CF -I$FB -I$FS -c codec/e72codec.c -o build/ec_linux.o
${X}g++ $CF -w -fpermissive -DYT_OWN_CONTAINERS -Itests/shim -Isym -Iui -Icore -Icodec -include tests/shim/net.h -include tests/shim/log.h tests/slow_test.cpp ${KP:-sym/kplayer.cpp} core/live.cpp core/mp4.cpp core/json.cpp build/ec_linux.o $FB/libavcodec/libavcodec.a $FB/libavutil/libavutil.a -static -Wl,--wrap=e72v_decode -Wl,--whole-archive -lpthread -Wl,--no-whole-archive -lm -o build/slow_test || exit 1
for c in ${COSTS:-20 45 70 110}; do COST=$c qemu-arm -cpu arm1136 build/slow_test tmp/m_v.mp4 tmp/m_a.mp4 2>&1 | grep -E "COST${V:+|log: play}"; done
