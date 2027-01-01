#!/bin/sh
# live_test: live channels in an ARM11 emulator. $1: folder with pieces (see README)
cd "$(dirname "$0")/.."; FB=${FB:-/home/claude/nokia/ffb/linux}; FS=${FS:-/home/claude/nokia/ffmpeg}; X=arm-linux-gnueabi-; CF="-O2 -marm -march=armv6 -mtune=arm1136j-s -mfloat-abi=soft"
${X}gcc $CF -I$FB -I$FS -c codec/e72codec.c -o build/ec_linux.o
${X}g++ $CF -w -fpermissive -DYT_OWN_CONTAINERS -Itests/shim -Isym -Iui -Icore -Icodec -include tests/shim/net.h -include tests/shim/log.h tests/live_test.cpp sym/kplayer.cpp core/live.cpp core/mp4.cpp core/json.cpp build/ec_linux.o $FB/libavcodec/libavcodec.a $FB/libavutil/libavutil.a -static -Wl,--whole-archive -lpthread -Wl,--no-whole-archive -lm -o build/live_test || exit 1
for k in ${KINDS:-sq emsg hls refused}; do timeout 200 qemu-arm -cpu arm1136 build/live_test ${1:-/tmp/live} $k; done
