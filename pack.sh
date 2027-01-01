#!/bin/sh
# Packs build/fp2/out into dist/KeyTube-<version>.sis, self-signed (S60 3rd Edition platform).
set -e
cd "$(dirname "$0")"
VERSION=$1
PY=${PY:-/home/claude/nokia/py27/bin/python2} ENS=${ENS:-/home/claude/nokia/ensymble/ensymble.py}
O=build/fp2/out; S=build/sis
mkdir -p cert dist $S/sys/bin $S/resource/apps $S/private/10003a3f/import/apps
if [ ! -f cert/cert.pem ]; then      # valid from 2008, so a phone with a wrong clock accepts it too
  openssl genrsa -traditional -out cert/key.pem 1024 2>/dev/null
  openssl req -new -key cert/key.pem -subj "/CN=KeyTube/O=KeyTube" -out cert/req.pem
  mkdir -p cert/ca; : > cert/ca/index.txt; echo 01 > cert/ca/serial
  printf '[ca]\ndefault_ca=d\n[d]\ndir=cert/ca\ndatabase=cert/ca/index.txt\nserial=cert/ca/serial\nnew_certs_dir=cert/ca\ndefault_md=sha1\npolicy=p\n[p]\ncommonName=supplied\norganizationName=optional\n' > cert/ca/ca.cnf
  openssl ca -batch -config cert/ca/ca.cnf -selfsign -keyfile cert/key.pem -startdate 20080101000000Z -enddate 20371231000000Z -notext -in cert/req.pem -out cert/cert.pem 2>cert/ca/log || { cat cert/ca/log; exit 1; }
fi
cp $O/keytube.exe $S/sys/bin/; cp $O/keytube.rsc $O/keytube_icon.mif $S/resource/apps/; cp $O/keytube_reg.rsc $S/private/10003a3f/import/apps/
$PY $ENS simplesis --uid=0xE72B4C50 --version=$VERSION --caption=KeyTube --vendor=KeyTube --cert=cert/cert.pem --privkey=cert/key.pem $S dist/KeyTube-$VERSION.sis </dev/null >build/sis.log 2>&1 || { cat build/sis.log; exit 1; }
ls -la dist/KeyTube-$VERSION.sis
