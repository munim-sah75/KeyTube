#!/bin/sh
# Linux, macOS and Android (Termux: first run  pkg install python nodejs )
cd "$(dirname "$0")" || exit 1
[ -x env/bin/python ] || python3 -m venv env || exit 1
X="default,deno"; [ -n "$TERMUX_VERSION" ] && X="default"
env/bin/python -m pip install -q --disable-pip-version-check -U "yt-dlp[$X]"
exec env/bin/python keytube_helper.py
