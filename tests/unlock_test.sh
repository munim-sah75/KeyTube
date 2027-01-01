#!/bin/sh
# unlock_test: sym/unlock.cpp with the real engine on this PC, a fake network and stand-in scripts
cd "$(dirname "$0")/.."; g++ -g -O1 -w -fpermissive -fsanitize=address,undefined -DYT_OWN_CONTAINERS -Itests/shim2 -Isym -Icore -Ijs -include tests/shim2/net.h -include tests/shim2/log.h -include tests/shim2/storage.h tests/unlock_test.cpp sym/unlock.cpp core/nfind.cpp core/json.cpp build/jspc/*.o -lm -lpthread -o build/unlock_test || exit 1
export ASAN_OPTIONS=detect_leaks=0 ROOT=/tmp/uroot; export BIGSTACK=1; exec build/unlock_test "$@"
