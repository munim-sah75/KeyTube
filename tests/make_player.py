#!/usr/bin/env python3
"""Makes stand-in player scripts with the shapes that YouTube's compiler gives the address function."""
import random, sys
def make(seed, how, wrap):
    R = random.Random(seed); words = ["w%d" % i for i in range(700)]
    for w in ("set", "alr", "yes"): words.insert(R.randrange(len(words)), w)
    pi = {w: words.index(w) for w in ("set", "alr", "yes")}; key = R.randrange(1, 9000)
    a = R.randrange(1, 5000); b = a ^ key; o = []
    pool = '"' + "}".join(words) + '".split("}")' if seed % 2 else "[" + ",".join('"%s"' % w for w in words) + "]"
    o.append("'use strict';" if seed % 3 else "")
    o.append("var aa=/[/\"]}{/g,P=%s,q=1;" % pool)
    o.append("var hlp;hlp=function(c,d){function e(){}e.prototype=d.prototype;c.prototype=new e;c.prototype.constructor=c};")
    o.append("document.addEventListener('x',function(){if(a)b;else{c}});window.setTimeout(zz,5),zz2();")
    o.append("g.Base=function(){this.m={}};g.Base.prototype.dispose=function(){};g.inh=function(c,d){c.prototype=Object.create(d.prototype)};")
    o.append("var Um=function(u,t){this.m={};this.t=t;this.u=u};hlp(Um,g.Base);")
    mul = R.randrange(3, 60)
    o.append("Um.prototype.set=function(k,v){this.m[k]=v};Um.prototype.get=function(k){return this.m[k]};Um.prototype.clone=function(){return this};"
             "Um.prototype.go=function(){var n=this.m.n;if(n){var h='ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_',r='';for(var i=0;i<n.length;i++)r+=h[(h.indexOf(n[i])*%d+i*7+%d)%%64];this.m.n=r}};" % (mul | 1, mul))
    acc = lambda v, w: "P[%s^%d]" % (v, pi[w] ^ key)
    tail = "e&&d.set(e,encodeURIComponent(f));return d}"
    if how == "args": o.append("var Xq;Xq=function(k,z,c,e,f){var x=k^z,d;d=new Um(c,!0);d[%s](%s,%s);%s;" % (acc("x", "set"), acc("x", "alr"), acc("x", "yes"), tail)); call = "Xq(%d,%d,a,b,c)" % (a, b)
    elif how == "one": o.append("function Xq(x,c,e,f){var d=new Um(c,true);d[%s](%s,%s);%s" % (acc("x", "set"), acc("x", "alr"), acc("x", "yes"), tail)); call = "Xq(%d,a,b,c)" % key
    elif how == "slot": o.append("g.S={v:0};g.Xq=function(c,e,f){var x=g.S.v^%d;var d=new Um(c,!0);d[%s](%s,%s);%s;" % (a, acc("x", "set"), acc("x", "alr"), acc("x", "yes"), tail)); call = "g.Xq(a,b,c)"
    elif how == "direct": o.append("var Xq=function(c,e,f){var d=new Um(c,!0);d[P[%d]](P[%d],P[%d]);%s;" % (pi["set"], pi["alr"], pi["yes"], tail)); call = "Xq(a,b,c)"
    else: o.append('var Xq;Xq=function(c,e,f){var d=new Um(c,!0);d.set("alr","yes");%s;' % tail); call = "Xq(a,b,c)"
    o.append("g.use=function(a,b,c){return %s};if(q)q=2;else q=3;for(var i=0;i<2;i++)q+=i;boom.fail();" % call)
    body = "\n".join(o)
    return ("(function(){var g={};" + body + "}).call(this);\n") if wrap == 1 else ("var _yt_player={};(function(g){var window=this;/*\n c } */\n" + body + "})(_yt_player);\n")
if __name__ == "__main__":
    open(sys.argv[4], "w").write(make(int(sys.argv[1]), sys.argv[2], int(sys.argv[3])))
