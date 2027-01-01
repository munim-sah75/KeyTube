#!/usr/bin/env python3
# third_party/* -> ui/licences.h (full texts for the Licences page). Run again when a licence file changes.
import re
L=[("RetroTube","Manoj Anasuri, MIT","RetroTube-LICENSE"),("RetroTLS","Manoj Anasuri, MIT","RetroTLS-LICENSE"),("BearSSL","Thomas Pornin, MIT","BearSSL-LICENSE"),
("FFmpeg","LGPL 2.1, plays the video and sound","FFmpeg-LGPL-2.1.txt"),("QuickJS-ng","MIT","quickjs/LICENSE"),("HarfBuzz","Old MIT","HarfBuzz-COPYING"),("stb_truetype","MIT or public domain","stb-LICENSE"),("Noto Sans Bengali","SIL Open Font License 1.1","NotoSansBengali-OFL.txt")]
def q(s): return '"'+"".join('\\'+c if c in '"\\' else c if 32<=ord(c)<127 else "".join("\\%03o"%b for b in c.encode()) for c in s)+'"'
out=["// made by tools_licences.py from third_party/, do not edit","struct Licence { const char* name; const char* note; const char* text; };","static const Licence kLicences[] = {"]
for n,note,f in L:
    t=open("third_party/"+f,encoding="utf-8").read().replace("\r","").replace("\f","\n\n")
    ps=[re.sub(r"\s+"," ",p).strip() for p in re.split(r"\n\s*\n",t)]
    rows=[]
    for p in ps:
        if not p or not re.search(r"\w",p): continue
        while len(p)>420:                        # a row must fit on the small screen
            k=p.rfind(" ",0,420); rows.append(p[:k]); p=p[k+1:]
        rows.append(p)
    out.append("  { %s, %s,"%(q(n),q(note))+"".join("\n    "+q(r)+' "\\n"' for r in rows)+" },")
out.append("};\n"); open("ui/licences.h","w").write("\n".join(out))
