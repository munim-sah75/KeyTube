#!/bin/sh
# builds the preview and makes screenshots in build/shots
cd "$(dirname "$0")/.."; FX=${FX:-/home/claude/ref/RetroTube/native-app/tests/data/fixtures}
mkdir -p build/shots; rm -f build/shots/*
g++ -g -fsanitize=address,undefined -std=gnu++98 -Wall -DYT_OWN_CONTAINERS -Icore -Iui $(pkg-config --cflags freetype2) tests/preview.cpp ui/ui.cpp core/ytv.cpp core/ytm.cpp core/json.cpp build/bnpc/*.o -lfreetype -lm -o build/preview || exit 1
export ASAN_OPTIONS=detect_leaks=0
R="build/preview 320 240 $FX build/shots"
$R "!home!ddd!home2!m!menu!" && $R "r!search!rrr!tabs!" && $R "ddott!player!o!paused!od!details!r!strip!dd!details2!ddddd!upnext!"
$R "doo tdo!x!" && $R "ddotdrrrrro!comments!dd!comments2!" && $R "ddotddo!descr!" && $R "S!results!m!resmenu!"
$R "rrr!you!d!you2!" "SAPISID=x" && $R "rrrdddddo!settings!dddo!settings2!o!x2!" "SAPISID=x" && $R "rrro!signin!ddd!signin2!" && $R "P!loading!" && $R "ddoPNd!detload!"
$R "ddotdro!like!rro!saved!" "SAPISID=x" && $R "rrrdo!history!" "SAPISID=x"
R="build/preview 240 320 $FX build/shots"; $R "d!p_home!dott!p_player!d!p_details!"
R="build/preview 320 240 $FX build/shots"
$R "rrrddddddddo!about!dddo!lic0!ddddo!lic1!dddddddddddddddddddd!lic2!"
$R "rrro!signin!ddd!signin2!ddd!signin3!o!nofile!" && CK=1 $R "rrro!s!ddddddo!nosignin!" && NET=-14 $R "d!nowifi!"; $R "rrrddddddo!st!dddo!conn!"
