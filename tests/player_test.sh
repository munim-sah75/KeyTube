#!/bin/sh
# player_test: the phone's player code in real time, in an ARM11 emulator
cd "$(dirname "$0")/.."; FB=${FB:-/home/claude/nokia/ffb/linux}; FS=${FS:-/home/claude/nokia/ffmpeg}; X=arm-linux-gnueabi-; CF="-O2 -marm -march=armv6 -mtune=arm1136j-s -mfloat-abi=soft"
${X}gcc $CF -I$FB -I$FS -c codec/e72codec.c -o build/ec_linux.o
${X}g++ $CF -w -fpermissive -DYT_OWN_CONTAINERS -Itests/shim -Isym -Iui -Icore -Icodec -include tests/shim/net.h -include tests/shim/log.h tests/player_test.cpp sym/kplayer.cpp core/live.cpp core/mp4.cpp core/json.cpp build/ec_linux.o $FB/libavcodec/libavcodec.a $FB/libavutil/libavutil.a -static -Wl,--whole-archive -lpthread -Wl,--no-whole-archive -lm -o build/player_test || exit 1
timeout 200 qemu-arm -cpu arm1136 build/player_test tmp/m_v.mp4 tmp/m_a.mp4
