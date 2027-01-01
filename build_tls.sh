#!/bin/bash
# RetroTLS core (KeyTube's copy in rtls/) + BearSSL as static libraries for the S60 3.2 SDK (uses the retrotls-s60 checkout)
RT=${RT:-/home/claude/ref/retrotls-s60}; TCK=${TCK:-/home/claude/nokia/symbian-s60v3-toolchain}
HERE=$(cd "$(dirname "$0")" && pwd)
cd "$RT" || exit 1
source <(sed -n '/^BR_DEFS=/,/^# -* pyd/p' build.sh)
BSSL=third_party/bearssl
TARGETS="fp2|$TCK/s60_32/|$TCK/csl-gcc/bin"
CORE_SRC="$HERE/rtls/rtls.c build/gen/rtls_ta.c"
build_bearssl && gen_ta && build_core_symbian
