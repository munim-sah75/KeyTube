#!/bin/sh
# Source for the public: dist/KeyTube-<version>-public-source.zip, WITHOUT the signing key. Stops if a key or a cookie is inside.
set -e; cd "$(dirname "$0")"; V=$(sed -n 's/.*KT_VERSION "\([0-9.]*\)".*/\1/p' ui/version.h); Z=dist/KeyTube-$V-public-source.zip; rm -f $Z
zip -qr $Z . -x 'cert/*' 'build/*' 'dist/*' 'tmp/*' '*/__pycache__/*' '*.pem' '*cookie*.txt' '*_log.txt'
D=$(mktemp -d); unzip -q $Z -d $D; if grep -rlE "^-----BEGIN .*PRIVATE KEY|SAPISID[[:space:]]+[A-Za-z0-9/_-]{20}" $D; then echo "SECRET INSIDE, not published"; rm -f $Z; exit 1; fi
rm -rf $D; ls -la $Z
