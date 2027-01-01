#include "nfind.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
namespace yt {

static const char* const kPrelude =
"var _result={};if(typeof globalThis===\"undefined\")var globalThis=this;"
"if(typeof XMLHttpRequest===\"undefined\")globalThis.XMLHttpRequest={prototype:{}};"
"globalThis.location={hash:\"\",host:\"www.youtube.com\",hostname:\"www.youtube.com\",href:\"https://www.youtube.com/watch?v=yt-dlp-wins\","
"origin:\"https://www.youtube.com\",password:\"\",pathname:\"/watch\",port:\"\",protocol:\"https:\",search:\"?v=yt-dlp-wins\",username:\"\"};"
"globalThis.document=Object.create(null);globalThis.navigator=Object.create(null);"
"globalThis.self=globalThis;globalThis.window=globalThis;";
const size_t kPiece = 48 * 1024;

namespace {
enum { TEnd, TId, TNum, TStr, TRe, TTpl, TP };
struct Tok { int p, n, m; char t; bool ctl; Tok() : p(0), n(0), m(-1), t(TEnd), ctl(false) {} };   // m: index of the matching bracket

inline bool IdCh(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '$' || (c & 0x80) || c == '\\'; }
inline bool Dig(char c) { return c >= '0' && c <= '9'; }

class Lex {
public:
    const char* s; int n, at; Vec<Tok> v; bool bad;
    Lex(const char* a, int len) : s(a), n(len), at(0), bad(false) {}
    void Start(int p) { at = p; v.clear(); look_ = false; bad = false; }
    bool Is(const Tok& t, const char* w) const { int l = (int)strlen(w); return t.n == l && (t.t == TId || t.t == TP) && !memcmp(s + t.p, w, l); }
    const Tok& Peek() { if (!look_) { Read(); look_ = true; } return la_; }
    int Take() { Peek(); look_ = false; v.push_back(la_); return (int)v.size() - 1; }
    // a bracket and everything up to its partner
    bool Group() {
        Vec<int> st;
        do {
            const Tok& t = Peek();
            if (t.t == TEnd || bad) return false;
            char c = t.t == TP && t.n == 1 ? s[t.p] : 0;
            bool ctl = false;
            if (c == '(' && v.size()) { const Tok& b = v[v.size() - 1]; ctl = b.t == TId && (Is(b, "if") || Is(b, "while") || Is(b, "for") || Is(b, "with")); }
            if (c == ')' || c == ']' || c == '}') {
                if (st.empty()) return false;
                int o = st[st.size() - 1];
                char w = s[v[o].p];
                if ((c == ')' && w != '(') || (c == ']' && w != '[') || (c == '}' && w != '{')) return false;
                la_.ctl = v[o].ctl;
                int i = Take();
                v[i].m = o; v[o].m = i;
                st.erase(st.begin() + (st.size() - 1));
            } else {
                int i = Take();
                if (c == '(' || c == '[' || c == '{') { v[i].ctl = ctl; st.push_back(i); }
            }
        } while (!st.empty());
        return true;
    }
    bool P(const char* w) { return Is(Peek(), w); }
    bool Open() { const Tok& t = Peek(); return t.t == TP && t.n == 1 && (s[t.p] == '(' || s[t.p] == '[' || s[t.p] == '{'); }
    bool Until(const char* w) { while (!P(w)) { if (Peek().t == TEnd || bad) return false; if (Open()) { if (!Group()) return false; } else Take(); } return true; }
    bool Stmt(int deep = 0) {
        if (deep > 60) return false;
        const Tok& t = Peek();
        if (t.t == TEnd || bad) return false;
        if (P("{")) return Group();
        if (P(";")) { Take(); return true; }
        if (t.t == TId) {
            if (P("function") || P("class")) { Take(); return Until("{") && Group(); }
            if (P("if")) {
                Take(); if (!P("(") || !Group() || !Stmt(deep + 1)) return false;
                if (P("else")) { Take(); return Stmt(deep + 1); }
                return true;
            }
            if (P("for") || P("while") || P("with")) { Take(); return P("(") && Group() && Stmt(deep + 1); }
            if (P("do")) { Take(); if (!Stmt(deep + 1) || !P("while")) return false; Take(); if (!P("(") || !Group()) return false; if (P(";")) Take(); return true; }
            if (P("switch")) { Take(); return P("(") && Group() && P("{") && Group(); }
            if (P("try")) {
                Take(); if (!P("{") || !Group()) return false;
                if (P("catch")) { Take(); if (P("(") && !Group()) return false; if (!P("{") || !Group()) return false; }
                if (P("finally")) { Take(); if (!P("{") || !Group()) return false; }
                return true;
            }
            bool async = P("async");
            Take();
            if (async && P("function")) return Until("{") && Group();
            if (P(":")) { Take(); return Stmt(deep + 1); }
        }
        for (;;) {
            const Tok& u = Peek();
            if (bad) return false;
            if (u.t == TEnd || P("}")) return true;
            if (P(";")) { Take(); return true; }
            if (Open()) { if (!Group()) return false; }
            else if (P(")") || P("]")) return false;
            else Take();
        }
    }
private:
    Tok la_; bool look_;
    bool ReOk() const {                                        // may a '/' here start a regular expression?
        if (v.empty()) return true;
        const Tok& b = v[v.size() - 1];
        if (b.t == TNum || b.t == TStr || b.t == TRe || b.t == TTpl) return false;
        if (b.t == TId) {
            static const char* const kw[] = { "return", "typeof", "case", "in", "of", "delete", "void", "throw", "new", "else", "do", "instanceof", "yield", "await", 0 };
            for (int i = 0; kw[i]; i++) if (Is(b, kw[i])) return true;
            return false;
        }
        char c = s[b.p];
        if (c == ')') return b.ctl;
        if (c == ']') return false;
        if (b.n == 2 && (c == '+' || c == '-') && s[b.p + 1] == c) return false;
        return true;
    }
    int Tpl(int p) {                                           // p: behind the opening back quote; returns behind the closing one
        while (p < n && s[p] != '`') {
            if (s[p] == '\\') { p += 2; continue; }
            if (s[p] == '$' && p + 1 < n && s[p + 1] == '{') {
                int d = 1; p += 2;
                while (p < n && d) {
                    char c = s[p];
                    if (c == '{') d++; else if (c == '}') d--;
                    else if (c == '`') { p = Tpl(p + 1); continue; }
                    else if (c == '"' || c == '\'') { for (p++; p < n && s[p] != c; p++) if (s[p] == '\\') p++; }
                    p++;
                }
                continue;
            }
            p++;
        }
        return p + 1;
    }
    void Read() {
        la_ = Tok();
        for (;;) {
            while (at < n && (s[at] == ' ' || s[at] == '\n' || s[at] == '\r' || s[at] == '\t')) at++;
            if (at + 1 < n && s[at] == '/' && s[at + 1] == '/') { while (at < n && s[at] != '\n') at++; }
            else if (at + 1 < n && s[at] == '/' && s[at + 1] == '*') { at += 2; while (at + 1 < n && !(s[at] == '*' && s[at + 1] == '/')) at++; at += 2; }
            else break;
        }
        if (at >= n) return;
        int p = at; char c = s[p];
        la_.p = p;
        if (c == '"' || c == '\'') {
            for (p++; p < n && s[p] != c; p++) if (s[p] == '\\') p++;
            if (p >= n) { bad = true; return; }
            la_.t = TStr; p++;
        } else if (c == '`') { p = Tpl(p + 1); la_.t = TTpl; if (p > n) { bad = true; return; } }
        else if (Dig(c) || (c == '.' && p + 1 < n && Dig(s[p + 1]))) {
            la_.t = TNum;
            bool hex = c == '0' && p + 1 < n && (s[p + 1] == 'x' || s[p + 1] == 'X');
            for (p++; p < n; p++) {
                if (IdCh(s[p]) || s[p] == '.') continue;
                if (!hex && (s[p] == '+' || s[p] == '-') && (s[p - 1] == 'e' || s[p - 1] == 'E')) continue;
                break;
            }
        } else if (IdCh(c) || c == '#' || c == '@') { la_.t = TId; for (p++; p < n && IdCh(s[p]); p++) {} }
        else if (c == '/' && ReOk()) {
            bool cls = false;
            for (p++; p < n && (cls || s[p] != '/'); p++) {
                if (s[p] == '\\') p++;
                else if (s[p] == '[') cls = true;
                else if (s[p] == ']') cls = false;
                else if (s[p] == '\n') { bad = true; return; }
            }
            for (p++; p < n && IdCh(s[p]); p++) {}
            la_.t = TRe;
        } else {
            la_.t = TP;
            static const char* const ops[] = { ">>>=", "...", "===", "!==", "**=", "<<=", ">>=", ">>>", "&&=", "||=", "?\?=", "=>", "==", "!=", "<=", ">=", "&&", "||", "??", "?.", "++", "--", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<", ">>", "**", 0 };
            p++;
            for (int i = 0; ops[i]; i++) {
                int l = (int)strlen(ops[i]);
                if (at + l <= n && !memcmp(s + at, ops[i], l)) {
                    if (l == 2 && c == '?' && ops[i][1] == '.' && at + 2 < n && Dig(s[at + 2])) continue;
                    p = at + l; break;
                }
            }
        }
        la_.n = p - la_.p;
        at = p;
    }
};

struct Range { int a, b; Range() : a(0), b(0) {} Range(int x, int y) : a(x), b(y) {} };

bool Num(const Lex& L, const Tok& t, double& out) {
    if (t.t != TNum || t.n > 30) return false;
    char b[32]; memcpy(b, L.s + t.p, t.n); b[t.n] = 0;
    if (b[0] == '0' && (b[1] | 32) == 'x') { out = (double)strtoul(b + 2, 0, 16); return true; }
    // plain digits, one dot, exponent: all that minified code has
    double v = 0; int i = 0, frac = 0; bool dot = false;
    for (; b[i]; i++) {
        if (Dig(b[i])) { v = v * 10 + (b[i] - '0'); if (dot) frac++; }
        else if (b[i] == '.') dot = true;
        else break;
    }
    int ex = 0;
    if ((b[i] | 32) == 'e') ex = atoi(b + i + 1); else if (b[i]) return false;
    for (ex -= frac; ex > 0; ex--) v *= 10;
    for (; ex < 0; ex++) v /= 10;
    out = v;
    return true;
}
bool Int(const Lex& L, const Tok& t, int& out) { double d; if (!Num(L, t, d) || d > 4294967295.0 || d != (double)(unsigned)d) return false; out = (int)(unsigned)d; return true; }
Str Text(const Lex& L, int a, int b) { return a < b ? Str(L.s + L.v[a].p, L.v[b - 1].p + L.v[b - 1].n - L.v[a].p) : Str(); }
bool One(const Lex& L, int i, char c) { return i >= 0 && i < (int)L.v.size() && L.v[i].t == TP && L.v[i].n == 1 && L.s[L.v[i].p] == c; }

// index behind "a.b[c](d).e" starting at i (i itself when there is none); lastCall: '(' of a call at the end, else -1
int Chain(const Lex& L, int i, int end, int& lastCall, bool calls) {
    lastCall = -1;
    int k = i;
    if (k >= end) return i;
    if (L.v[k].t == TId) k++;
    else if (One(L, k, '(') && L.v[k].m > 0) k = L.v[k].m + 1;
    else return i;
    while (k < end) {
        if (One(L, k, '.') && k + 1 < end && L.v[k + 1].t == TId) { k += 2; lastCall = -1; }
        else if (One(L, k, '[') && L.v[k].m > 0) { k = L.v[k].m + 1; lastCall = -1; }
        else if (calls && One(L, k, '(') && L.v[k].m > 0) { lastCall = k; k = L.v[k].m + 1; }
        else break;
    }
    return k;
}
bool IsAssignOp(const Lex& L, int i) {
    if (i >= (int)L.v.size() || L.v[i].t != TP) return false;
    const Tok& t = L.v[i]; const char* p = L.s + t.p;
    if (p[t.n - 1] != '=') return false;
    if (t.n == 1) return true;
    if (t.n == 2) return p[0] != '=' && p[0] != '!' && p[0] != '<' && p[0] != '>';
    return !(t.n == 3 && p[1] == '=');                         // not === !==
}
bool TopComma(const Lex& L, int a, int b) {
    for (int i = a; i < b; i++) { if (L.v[i].m > i) i = L.v[i].m; else if (One(L, i, ',')) return true; }
    return false;
}
// comma separated parts of (a, b)
void Split(const Lex& L, int a, int b, Vec<Range>& out) {
    out.clear();
    if (a >= b) return;
    int s = a;
    for (int i = a; i < b; i++) { if (L.v[i].m > i) i = L.v[i].m; else if (One(L, i, ',')) { out.push_back(Range(s, i)); s = i + 1; } }
    out.push_back(Range(s, b));
}

// ejs getPosition: 5 | x^5 | 5^x | pool[...any of these...]
bool Pos(const Lex& L, int a, int b, int& val, bool& isXor) {
    while (b - a >= 2 && One(L, a, '(') && L.v[a].m == b - 1) { a++; b--; }
    if (b <= a) return false;
    if (b - a == 1) { isXor = false; return Int(L, L.v[a], val); }
    int lc, e = Chain(L, a, b, lc, true);
    if (e == b && One(L, b - 1, ']') && L.v[b - 1].m > a) return Pos(L, L.v[b - 1].m + 1, b - 1, val, isXor);
    int x = -1, count = 0;
    for (int i = a; i < b; i++) {
        const Tok& t = L.v[i];
        if (t.m > i) { i = t.m; continue; }
        if (t.t != TP) continue;
        char c = L.s[t.p];
        if (t.n == 1 && c == '^') { x = i; count++; }
        else if (c == '|' || c == ',' || c == '?' || c == ':' || (t.n >= 2 && c == '&') || IsAssignOp(L, i) || (t.n == 2 && c == '=')) return false;
    }
    if (x < 0) return false;
    isXor = true;
    if (x == b - 2 && Int(L, L.v[b - 1], val)) return true;
    if (count == 1 && x == a + 1 && Int(L, L.v[a], val)) return true;
    return false;
}

bool HasNewTrue(const Lex& L, int a, int b) {
    Vec<Range> args;
    for (int i = a; i < b; i++) {
        if (L.v[i].t != TId || !L.Is(L.v[i], "new") || (i > a && One(L, i - 1, '.'))) continue;
        int lc, k = Chain(L, i + 1, b, lc, false);
        if (k <= i + 1 || !One(L, k, '(') || L.v[k].m < 0) continue;
        Split(L, k + 1, L.v[k].m, args);
        if (args.size() < 2) continue;
        const Range& r = args[1];
        if (r.b - r.a == 1 && L.Is(L.v[r.a], "true")) return true;
        if (r.b - r.a == 2 && One(L, r.a, '!') && L.v[r.a + 1].n == 1 && L.s[L.v[r.a + 1].p] == '0') return true;
    }
    return false;
}

struct Key { int key; bool direct; Key() : key(0), direct(false) {} };
void XorKeys(const Lex& L, int a, int b, const int* pool, Vec<Key>& out) {
    Vec<Range> args;
    for (int i = a + 1; i < b; i++) {
        if (!One(L, i, '(') || L.v[i].m < 0 || !One(L, i - 1, ']')) continue;
        int o = L.v[i - 1].m;
        if (o <= a) continue;
        const Tok& before = L.v[o - 1];
        if (!(before.t == TId || One(L, o - 1, ')') || One(L, o - 1, ']'))) continue;
        int k1, k2, k3; bool x1, x2, x3;
        if (!Pos(L, o + 1, i - 1, k1, x1)) continue;
        Split(L, i + 1, L.v[i].m, args);
        if (args.size() < 2 || !Pos(L, args[0].a, args[0].b, k2, x2) || !Pos(L, args[1].a, args[1].b, k3, x3)) continue;
        if ((k1 ^ k2) != pool[1] || (k2 ^ k3) != pool[2]) continue;
        Key k; k.direct = !x1 && !x2 && !x3; k.key = k.direct ? 0 : k1 ^ pool[0];
        bool seen = false;
        for (size_t j = 0; j < out.size(); j++) if (out[j].key == k.key && out[j].direct == k.direct) seen = true;
        if (!seen) out.push_back(k);
    }
}

// a call name(1, 2 or name(1 with the wanted key somewhere in the script
bool FindArgs(const char* s, int n, const Str& name, int key, Str& args) {
    int l = (int)name.size();
    if (!l) return false;
    for (const char* p = s; (p = (const char*)memchr(p, name[0], s + n - p - l)) != 0; p++) {
        if (memcmp(p, name.data(), l) || IdCh(p[l]) || (p > s && IdCh(p[-1]))) { if (p + l + 1 >= s + n) break; continue; }
        const char* q = p + l;
        if (*q == ')' && q[1] == '(') q++;
        if (*q != '(') continue;
        Lex L(s, n);
        L.Start((int)(q + 1 - s));
        for (int i = 0; i < 4; i++) L.Take();
        int a, b;
        if (!Int(L, L.v[0], a) || !(One(L, 1, ',') || One(L, 1, ')'))) continue;
        if (One(L, 1, ',') && Int(L, L.v[2], b) && (One(L, 3, ',') || One(L, 3, ')')) && ((a ^ b) == key || a + b == key || a - b == key)) { args = Text(L, 0, 3) + ", "; return true; }
        if (a == key) { args = Text(L, 0, 1) + ", "; return true; }
    }
    return false;
}

Str I2(int v) { char b[16]; sprintf(b, "%d", v); return b; }

// ejs resolveOp: "var x = this.a ^ 5" -> "this.a = <key ^ 5>"
Str ResolveOp(const Lex& L, int a, int b, int key) {
    int from = -1;
    if (L.Is(L.v[a], "var") || L.Is(L.v[a], "let") || L.Is(L.v[a], "const")) {
        Vec<Range> d;
        Split(L, a + 1, One(L, b - 1, ';') ? b - 1 : b, d);
        for (size_t i = 0; i < d.size() && from < 0; i++) if (d[i].b - d[i].a >= 3 && One(L, d[i].a + 1, '=')) { from = d[i].a + 2; b = d[i].b; }
    } else {
        int lc, e = Chain(L, a, b, lc, true);
        if (e > a && e < b && IsAssignOp(L, e)) { from = e + 1; if (One(L, b - 1, ';')) b--; if (TopComma(L, a, b)) return ""; }
    }
    if (from < 0 || from >= b) return "";
    int op = -1;
    for (int i = from; i < b; i++) {
        if (L.v[i].m > i) { i = L.v[i].m; continue; }
        if (L.v[i].t == TP && !One(L, i, '.')) { if (op >= 0 || i == from) return ""; op = i; }
    }
    int lc;
    #define KT_MEMBER(x, y) (Chain(L, x, y, lc, true) == (y) && (y) - (x) >= 3 && lc < 0)
    if (op < 0) return KT_MEMBER(from, b) ? Text(L, from, b) + " = " + I2(key) : Str();
    bool left = KT_MEMBER(from, op);
    int sa = left ? from : op + 1, sb = left ? op : b, li = left ? op + 1 : from, le = left ? b : op, v;
    if (!KT_MEMBER(sa, sb) || le - li != 1 || !Int(L, L.v[li], v)) return "";
    if (L.v[op].n != 1) return "";
    int r;
    switch (L.s[L.v[op].p]) {
    case '%': r = v > key ? key : key + v; break;
    case '^': r = key ^ v; break;
    case '+': r = key - v; break;
    case '-': r = left ? key + v : v - key; break;
    case '&': case '|': r = key; break;
    default: return "";
    }
    return Text(L, sa, sb) + " = " + I2(r);
}

// Long names: the player's own names are one to three letters, and "name" and "code" refer to them.
Str Solver(const Str& name, const Str& args, const Str& code) {
    return "function(_kt_n,_kt_s){" + code + (code.empty() ? "" : ";") + "var _kt_u=(" + name + ")(" + args + "\"https://youtube.com/watch?v=yt-dlp-wins\",\"s\",_kt_s?encodeURIComponent(_kt_s):undefined);_kt_u.set(\"n\",_kt_n);"
           "var _kt_p=Object.getPrototypeOf(_kt_u),_kt_k=Object.keys(_kt_p).concat(Object.getOwnPropertyNames(_kt_p));"
           "for(var _kt_i=0;_kt_i<_kt_k.length;_kt_i++)if([\"constructor\",\"set\",\"get\",\"clone\"].indexOf(_kt_k[_kt_i])<0){_kt_u[_kt_k[_kt_i]]();break}"
           "if(_kt_s){var _kt_a=_kt_u.get(\"s\");return _kt_a?decodeURIComponent(_kt_a):null}return _kt_u.get(\"n\")}";
}

// functions a top-level statement defines: name text and the tokens of the body
struct Fn { Str name; int a, b; Fn() : a(0), b(0) {} };
bool FnAt(const Lex& L, int i, int end, Fn& f) {
    if (i >= end || !L.Is(L.v[i], "function")) return false;
    int k = i + 1;
    if (One(L, k, '*')) k++;
    if (k < end && L.v[k].t == TId) k++;
    if (!One(L, k, '(') || L.v[k].m < 0) return false;
    k = L.v[k].m + 1;
    if (!One(L, k, '{') || L.v[k].m < 0) return false;
    f.a = k + 1; f.b = L.v[k].m;
    return true;
}
void Functions(const Lex& L, Vec<Fn>& out) {
    out.clear();
    int e = (int)L.v.size();
    if (!e) return;
    Fn f;
    if (L.Is(L.v[0], "function")) { if (FnAt(L, 0, e, f)) { int k = One(L, 1, '*') ? 2 : 1; f.name = Text(L, k, k + 1); out.push_back(f); } return; }
    if (L.Is(L.v[0], "var") || L.Is(L.v[0], "let") || L.Is(L.v[0], "const")) {
        Vec<Range> d;
        Split(L, 1, One(L, e - 1, ';') ? e - 1 : e, d);
        for (size_t i = 0; i < d.size(); i++)
            if (d[i].b - d[i].a > 3 && One(L, d[i].a + 1, '=') && FnAt(L, d[i].a + 2, d[i].b, f)) { f.name = Text(L, d[i].a, d[i].a + 1); out.push_back(f); }
        return;
    }
    int lc, k = Chain(L, 0, e, lc, true);
    if (k > 0 && One(L, k, '=') && FnAt(L, k + 1, e, f)) {
        int after = f.b + 1;
        if (after < e && !One(L, after, ';')) return;           // function(){...}(), or a list
        f.name = Text(L, 0, k); out.push_back(f);
    }
}

// Direct statements of a function body, one after the other
struct Body {
    const Lex& L; int i, end;
    Body(const Lex& l, int a, int b) : L(l), i(a), end(b) {}
    bool Next(int& a, int& b) {                                 // good enough for the first statements: up to ';' or a block end
        if (i >= end) return false;
        a = i;
        bool block = L.v[i].t == TId && (L.Is(L.v[i], "function") || L.Is(L.v[i], "if") || L.Is(L.v[i], "for") || L.Is(L.v[i], "while") || L.Is(L.v[i], "try") || L.Is(L.v[i], "switch") || L.Is(L.v[i], "catch") || L.Is(L.v[i], "finally") || L.Is(L.v[i], "else") || L.Is(L.v[i], "class"));
        while (i < end) {
            if (One(L, i, ';')) { i++; break; }
            if (L.v[i].m > i) { bool cur = One(L, i, '{'); i = L.v[i].m + 1; if (cur && block) break; }
            else i++;
        }
        b = i;
        return true;
    }
};

bool PoolOf(const Lex& L, int* pool) {
    int e = (int)L.v.size();
    for (int i = 0; i + 1 < e; i++) {
        if (!One(L, i, '=')) continue;                         // initialisers of this statement only
        if (i + 6 < e && L.v[i + 1].t == TStr && One(L, i + 2, '.') && L.Is(L.v[i + 3], "split") && One(L, i + 4, '(') && L.v[i + 5].t == TStr && One(L, i + 6, ')')) {
            // decode the text and count the parts without keeping them
            const char* p = L.s + L.v[i + 1].p + 1; const char* q = p + L.v[i + 1].n - 2;
            Str d = Str(L.s + L.v[i + 5].p + 1, L.v[i + 5].n - 2);
            if (d.size() == 2 && d[0] == '\\') d = Str(d.data() + 1, 1);
            if (d.empty()) continue;
            int idx = 0, si = -1, ai = -1, yi = -1; Str w;
            for (;; ) {
                bool stop = p >= q;
                if (stop || (!strncmp(p, d.c_str(), d.size()) && p + d.size() <= q)) {
                    if (si < 0 && w == "set") si = idx;
                    if (ai < 0 && w == "alr") ai = idx;
                    if (yi < 0 && w == "yes") yi = idx;
                    if (stop) break;
                    idx++; w.clear(); p += d.size();
                    continue;
                }
                if (*p == '\\' && p + 1 < q) p++;
                if (w.size() < 8) w += *p;
                p++;
            }
            if (si >= 0 && ai >= 0 && yi >= 0) { pool[0] = si; pool[1] = si ^ ai; pool[2] = ai ^ yi; return true; }
        } else if (One(L, i + 1, '[') && L.v[i + 1].m - i > 1000) {
            int idx = 0, si = -1, ai = -1, yi = -1, m = L.v[i + 1].m;
            for (int k = i + 2; k < m; k++) {
                if (L.v[k].m > k) { k = L.v[k].m; continue; }
                if (One(L, k, ',')) idx++;
                else if (L.v[k].t == TStr && L.v[k].n == 5) {
                    const char* c = L.s + L.v[k].p + 1;
                    if (si < 0 && !memcmp(c, "set", 3)) si = idx;
                    if (ai < 0 && !memcmp(c, "alr", 3)) ai = idx;
                    if (yi < 0 && !memcmp(c, "yes", 3)) yi = idx;
                }
            }
            if (si >= 0 && ai >= 0 && yi >= 0) { pool[0] = si; pool[1] = si ^ ai; pool[2] = ai ^ yi; return true; }
        }
        if (i + 1 < e && L.v[i + 1].m > i) i = L.v[i + 1].m;
    }
    return false;
}
} // namespace

bool JsPieces::Open(char* js, size_t len, Str& err, Str& info) {
    js_ = js; st_.clear(); vars_ = ""; tail_ = ""; strict_ = false; step_ = 0; at_ = 0;
    Lex L(js, (int)len);
    // ---- the wrapper: (function(){...}).call(this)  or  var x={};(function(g){var window=this;...})(x)
    L.Start(0);
    bool second = false;
    if (!L.P("(")) { if (!L.Stmt()) { err = "start"; return false; } second = true; }
    // what the wrapper defines becomes global: "var x={}" and the function's parameter g
    Str head = second ? Text(L, 0, (int)L.v.size()) + ";" : Str(), rootName = second && L.v.size() > 1 ? Text(L, 1, 2) : Str();
    int at0 = (int)L.v.size();
    for (int i = 0; i < 3; i++) L.Take();
    if (!One(L, at0, '(') || !L.Is(L.v[at0 + 1], "function")) { err = "not the expected script"; return false; }
    if (!One(L, at0 + 2, '(')) L.Take();
    int g = 0;
    while (!L.P("{")) { if (L.Peek().t == TEnd || ++g > 40) { err = "no function body"; return false; } L.Take(); }
    { size_t q = L.v.size(); if (q > 2 && L.v[q - 2].t == TId && !rootName.empty()) head += "var " + Text(L, (int)q - 2, (int)q - 1) + "=" + rootName + ";"; }
    vars_ = kPrelude + head;
    int pos = L.v[L.Take()].p + 1;

    // ---- every statement of the big function
    Vec<Range> drop, calls, fns; Vec<Str> helpers;
    int count = 0, pool[3], bodyEnd = 0; bool havePool = false;
    bool first = second;
    Vec<Fn> fl;
    for (;;) {
        L.Start(pos);
        if (L.P("}")) { bodyEnd = L.Peek().p; break; }
        if (L.Peek().t == TEnd || !L.Stmt()) { err = "stopped at " + I2(pos) + ", statement " + I2(count); return false; }
        int e = (int)L.v.size(), a = L.v[0].p, b = L.v[e - 1].p + L.v[e - 1].n;
        pos = b;
        if (first) { first = false; drop.push_back(Range(a, b)); continue; }
        St me; me.a = a; me.b = b; me.fn = L.Is(L.v[0], "function") || (L.Is(L.v[0], "async") && e > 1 && L.Is(L.v[1], "function"));
        st_.push_back(me);
        if (L.Is(L.v[0], "var")) {                              // names are known everywhere in the function, before their line
            Vec<Range> d;
            Split(L, 1, One(L, e - 1, ';') ? e - 1 : e, d);
            for (size_t i = 0; i < d.size(); i++) if (d[i].b > d[i].a && L.v[d[i].a].t == TId) { vars_ += i ? "," : "var "; vars_ += Text(L, d[i].a, d[i].a + 1); }
            vars_ += ";";
        }
        if (count++ < 30 && !havePool) havePool = PoolOf(L, pool);
        static const char* const keep[] = { "var", "let", "const", "function", "class", "if", "for", "while", "do", "switch", "try", "with", "return", "throw", "async", 0 };
        bool decl = One(L, 0, '{') || One(L, 0, ';');
        for (int i = 0; keep[i] && !decl; i++) decl = L.Is(L.v[0], keep[i]);
        if (!decl) {
            int end = One(L, e - 1, ';') ? e - 1 : e, lc, k = Chain(L, 0, end, lc, true);
            if (TopComma(L, 0, end)) { drop.push_back(Range(a, b)); continue; }
            if (end == 1 && L.v[0].t == TStr && L.v[0].n == 12 && !memcmp(js + a + 1, "use strict", 10)) strict_ = true;
            if (end == 1 && (L.v[0].t == TStr || L.v[0].t == TNum)) { drop.push_back(Range(a, b)); continue; }
            if (k > 0 && k < end && IsAssignOp(L, k)) {
                Functions(L, fl);
                for (size_t i = 0; i < fl.size(); i++) {        // a helper sets X.prototype directly in its body
                    Body bd(L, fl[i].a, fl[i].b); int x, y, c2;
                    while (bd.Next(x, y)) {
                        int z = Chain(L, x, y, c2, true);
                        if (z - x >= 3 && z < y && IsAssignOp(L, z) && L.Is(L.v[z - 1], "prototype") && One(L, z - 2, '.')) { helpers.push_back(fl[i].name); break; }
                    }
                }
            } else if (k == end && lc > 0) { calls.push_back(Range(a, b)); calls.push_back(Range(L.v[0].p, L.v[lc - 1].p + L.v[lc - 1].n)); continue; }
            else { drop.push_back(Range(a, b)); continue; }
        }
        if (L.Is(L.v[0], "var") || L.Is(L.v[0], "function") || !decl) {
            Functions(L, fl);
            for (size_t i = 0; i < fl.size(); i++) {
                bool hit = HasNewTrue(L, fl[i].a, fl[i].b);
                for (int k = fl[i].a; k + 3 < fl[i].b && !hit; k++) hit = L.v[k].t == TStr && L.v[k].n == 5 && !memcmp(js + L.v[k].p + 1, "alr", 3);
                if (hit) { fns.push_back(Range(a, b)); break; }
            }
        }
    }
    int removed = 0;
    for (size_t i = 0; i < calls.size(); i += 2) {
        const Range& c = calls[i + 1];
        bool ok = false;
        for (size_t h = 0; h < helpers.size() && !ok; h++) ok = (int)helpers[h].size() == c.b - c.a && !memcmp(helpers[h].data(), js + c.a, c.b - c.a);
        if (!ok) drop.push_back(calls[i]);
    }
    for (size_t i = 0; i < drop.size(); i++) { memset(js + drop[i].a, ' ', drop[i].b - drop[i].a); removed++; }

    // ---- the function that builds a film address
    Vec<Str> out;
    for (size_t i = 0; i < fns.size(); i++) {
        L.Start(fns[i].a);
        if (!L.Stmt()) continue;
        Functions(L, fl);
        for (size_t j = 0; j < fl.size(); j++) {
            const Fn& f = fl[j];
            Body bd(L, f.a, f.b); int a, b; bool direct = false;
            while (bd.Next(a, b)) {                             // x.set("alr","yes") as a statement
                int e = One(L, b - 1, ';') ? b - 1 : b;
                if (e - a >= 7 && One(L, e - 1, ')') && L.v[e - 1].m == e - 5 && L.v[e - 4].t == TStr && L.v[e - 2].t == TStr && L.v[e - 4].n == 5 && L.v[e - 2].n == 5 &&
                    !memcmp(js + L.v[e - 4].p + 1, "alr", 3) && !memcmp(js + L.v[e - 2].p + 1, "yes", 3)) direct = true;
            }
            if (direct) { out.push_back(Solver(f.name, "", "")); continue; }
            if (!havePool || !HasNewTrue(L, f.a, f.b)) continue;
            Vec<Key> keys;
            XorKeys(L, f.a, f.b, pool, keys);
            for (size_t k = 0; k < keys.size(); k++) {
                if (keys[k].direct) { out.push_back(Solver(f.name, "", "")); continue; }
                Str nm = f.name, args;
                for (size_t d = nm.size(); d-- > 0; ) if (nm[d] == '.') { nm = nm.substr(d + 1); break; }
                if (FindArgs(js, bodyEnd, nm, keys[k].key, args)) { out.push_back(Solver(f.name, args, "")); continue; }
                Body b2(L, f.a, f.b);
                for (int q = 0; q < 5 && b2.Next(a, b); q++) {
                    Str c = ResolveOp(L, a, b, keys[k].key);
                    if (!c.empty()) { out.push_back(Solver(f.name, "", c)); break; }
                }
            }
        }
    }
    info = I2(count) + " statements, " + I2(removed) + " removed, words " + (havePool ? "found" : "not found") + ", " + I2((int)fns.size()) + " candidates, " + I2((int)out.size()) + " solvers";
    if (out.empty()) { err = "puzzle function not found"; return false; }
    Str add = "_result.n=function(_kt_v){var _kt_c;if(_kt_v.slice(0,2)===\"s:\"){_kt_c=_kt_v.slice(2);_kt_v=undefined}var _kt_g=[";
    for (size_t i = 0; i < out.size(); i++) { if (i) add += ","; add += out[i]; }
    add += "],_kt_r=[],_kt_e=[];for(var _kt_j=0;_kt_j<_kt_g.length;_kt_j++)try{var _kt_x=_kt_g[_kt_j](_kt_v,_kt_c);"
           "if(typeof _kt_x==\"string\"&&_kt_x!==(_kt_c||_kt_v)&&_kt_r.indexOf(_kt_x)<0)_kt_r.push(_kt_x)}catch(_kt_z){_kt_e.push(String(_kt_z))}"
           "if(!_kt_r.length)throw new Error(\"no answer: \"+_kt_e.join(\", \"));return _kt_r.join(\" \")};";
    tail_ = add;
    // the dropped statements leave the list (their text is spaces now)
    Vec<St> left;
    for (size_t i = 0; i < st_.size(); i++) if (js[st_[i].a] != ' ') left.push_back(st_[i]);
    st_ = left;
    return true;
}

bool JsPieces::Next(Str& out) {
    out = strict_ && step_ ? "\"use strict\";" : "";
    if (step_ == 0) { out = vars_; vars_ = Str(); step_ = 1; return true; }
    while (step_ == 1 || step_ == 2) {                          // functions first: they may be used before their line
        for (; at_ < st_.size(); at_++) {
            const St& s = st_[at_];
            if (s.fn != (step_ == 1)) continue;
            if (out.size() > 20 && out.size() + (s.b - s.a) > kPiece) return true;
            out.append(js_ + s.a, s.b - s.a);
            out += "\n";
        }
        at_ = 0; step_++;
        if (out.size() > 20) return true;
    }
    if (step_ == 3) { step_ = 4; out += tail_; return true; }
    return false;
}
} // namespace yt
