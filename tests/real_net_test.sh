#!/bin/bash
# real_net_test [net.cpp]: the real network code on this PC (needs the retrotls-s60 checkout for BearSSL)
cd "$(dirname "$0")/.."; SRC=${1:-sym/net.cpp}; RT=${RT:-/home/claude/ref/retrotls-s60}; B=build/rnt; rm -rf $B; mkdir -p $B/root $B/inc; trap 'kill $SP 2>/dev/null' EXIT
python3 -I tests/net_server.py $B/root & SP=$!; for i in $(seq 50); do [ -s $B/root/port ] && break; sleep .1; done
sed -E "s#^CERTS? *=.*##" $RT/tools/gen_ta.py > /dev/null
gcc -g -w -I$RT/third_party/bearssl/inc -I$RT/third_party/bearssl/src $RT/third_party/bearssl/tools/*.c $RT/build/pc/libbearssl.a -o $B/brssl || exit 1
(echo '#include "rtls_ta.h"'; $B/brssl ta $B/root/ca.pem 2>/dev/null | sed 's/static const br_x509_trust_anchor TAs/const br_x509_trust_anchor rtls_tas/; s/^#define TAs_NUM.*/const size_t rtls_tas_num = 1;/'; echo 'const unsigned long rtls_build_days = 1; const char rtls_build_date[]="t"; const char *const rtls_ta_names[]={"t"};') > $B/ta.c
cp $SRC $B/net.cpp; cp sym/net.h $B/inc/net.h; D=; if [ "$CRASH" ]; then D=-DCRASH_TEST; sed -i 's/^    PickLane(aJob->iUrl);/    { extern int gCrashNow; if (gCrashNow) { gCrashNow = 0; TBuf8<4> b; b.Append(_L8("12345")); } }\n&/; 1i int gCrashNow;' $B/net.cpp; fi
S="-g -O1 -w -fsanitize=address,undefined -fno-sanitize=alignment"
gcc $S -Irtls -I$RT/third_party/bearssl/inc -c rtls/rtls.c -o $B/rtls.o && gcc $S -Irtls -I$RT/third_party/bearssl/inc -c $B/ta.c -o $B/ta.o || exit 1
g++ $S -fpermissive -fno-lifetime-dse -Itests/shim3 -I$B/inc -Irtls $D tests/real_net_test.cpp $B/net.cpp $B/rtls.o $B/ta.o $RT/build/pc/libbearssl.a -lz -lpthread -o $B/t || exit 1
ROOT=$B/root ASAN_OPTIONS=detect_leaks=0 timeout 120 $B/t
