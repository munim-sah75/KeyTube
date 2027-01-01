#include "live.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
namespace yt {

static bool Line(const Str& b, size_t& at, Str& out) {
    if (at >= b.size()) return false;
    size_t e = b.find('\n', at);
    if (e == Str::npos) e = b.size();
    size_t z = e;
    while (z > at && (b[z - 1] == '\r' || b[z - 1] == ' ')) z--;
    out = b.substr(at, z - at);
    at = e + 1;
    return true;
}
static bool Starts(const Str& s, const char* p) { size_t n = strlen(p); return s.size() >= n && !memcmp(s.data(), p, n); }
static Str Join(const Str& base, const Str& u) {
    if (Starts(u, "https://") || Starts(u, "http://")) return u;
    size_t host = base.find("://");
    if (host == Str::npos) return u;
    host += 3;
    if (!u.empty() && u[0] == '/') { size_t e = base.find('/', host); return base.substr(0, e) + u; }
    size_t q = base.find('?'), n = q == Str::npos ? base.size() : q;
    while (n > host && base[n - 1] != '/') n--;
    return base.substr(0, n) + u;
}
static Str Attr(const Str& l, const char* name) {              // NAME=value or NAME="value"
    size_t p = 0, n = strlen(name);
    for (;;) {
        p = l.find(name, p);
        if (p == Str::npos) return "";
        if ((p == 0 || l[p - 1] == ',' || l[p - 1] == ':') && p + n < l.size() && l[p + n] == '=') break;
        p++;
    }
    p += n + 1;
    if (p < l.size() && l[p] == '"') { size_t e = l.find('"', p + 1); return l.substr(p + 1, e == Str::npos ? Str::npos : e - p - 1); }
    size_t e = l.find(',', p);
    return l.substr(p, e == Str::npos ? Str::npos : e - p);
}

bool HlsPick(const Str& b, const Str& base, int maxH, Str& url, int& wOut, int& hOut, Str& info) {
    size_t at = 0; Str l; int best = -1, bestFps = 0; long bestBw = 0; int count = 0;
    while (Line(b, at, l)) {
        if (!Starts(l, "#EXT-X-STREAM-INF:")) continue;
        Str u;
        while (Line(b, at, u) && (u.empty() || u[0] == '#')) {}
        if (u.empty()) break;
        Str res = Attr(l, "RESOLUTION"), codecs = Attr(l, "CODECS");
        size_t x = res.find('x');
        int h = x == Str::npos ? 0 : atoi(res.c_str() + x + 1), fps = atoi(Attr(l, "FRAME-RATE").c_str());
        long bw = atol(Attr(l, "BANDWIDTH").c_str());
        if (!codecs.empty() && (codecs.find("avc1") == Str::npos || codecs.find("mp4a") == Str::npos)) continue;   // video and sound in one
        count++;
        bool take;
        if (best < 0) take = true;
        else if (h == best) take = (fps <= 30) != (bestFps <= 30) ? fps <= 30 : bw < bestBw;
        else if (best > maxH) take = h < best;
        else take = h > best && h <= maxH;
        if (take) { best = h; wOut = atoi(res.c_str()); hOut = h; bestFps = fps; bestBw = bw; url = Join(base, u); }
    }
    char t[80]; sprintf(t, "%d kinds, taken %dp %d fps %ld kbit/s", count, best, bestFps, bestBw / 1000);
    info = t;
    return best >= 0;
}

bool HlsRead(const Str& b, const Str& base, HlsList& out) {
    out = HlsList();
    if (b.find("#EXTM3U") == Str::npos) return false;
    size_t at = 0; Str l; long seq = 0; int ms = 0; bool jump = false;
    while (Line(b, at, l)) {
        if (l.empty()) continue;
        if (Starts(l, "#EXT-X-TARGETDURATION:")) out.targetMs = atoi(l.c_str() + 22) * 1000;
        else if (Starts(l, "#EXT-X-MEDIA-SEQUENCE:")) seq = atol(l.c_str() + 22);
        else if (Starts(l, "#EXT-X-ENDLIST")) out.ended = true;
        else if (Starts(l, "#EXT-X-DISCONTINUITY") && !Starts(l, "#EXT-X-DISCONTINUITY-SEQUENCE")) jump = true;
        else if (Starts(l, "#EXTINF:")) {
            const char* p = l.c_str() + 8; ms = atoi(p) * 1000;
            while (*p >= '0' && *p <= '9') p++;
            if (*p == '.') { int f = 100; for (p++; *p >= '0' && *p <= '9' && f; p++, f /= 10) ms += (*p - '0') * f; }
        } else if (l[0] != '#') {
            HlsSeg s; s.seq = seq++; s.ms = ms; s.jump = jump; s.url = Join(base, l);
            out.segs.push_back(s);
            jump = false;
        }
    }
    if (out.targetMs < 500) out.targetMs = 500;
    return true;
}

long LiveSeqOf(const unsigned char* p, size_t n) {
    static const char k[] = "Sequence-Number: ";
    size_t m = sizeof k - 1;
    if (n > 8192) n = 8192;                                     // it stands near the start
    for (size_t i = 0; i + m < n; i++) if (p[i] == 'S' && !memcmp(p + i, k, m)) {
        long v = 0; bool any = false;
        for (i += m; i < n && p[i] >= '0' && p[i] <= '9'; i++) { v = v * 10 + (p[i] - '0'); any = true; }
        return any ? v : -1;
    }
    return -1;
}

namespace {
struct Pes {
    int pid; Str buf; bool on; U64 pts, dts;
    Pes() : pid(-1), on(false), pts(0), dts(0) {}
};
U64 Stamp(const unsigned char* p) { return ((U64)(p[0] >> 1 & 7) << 30) | ((U64)p[1] << 22) | ((U64)(p[2] >> 1) << 15) | ((U64)p[3] << 7) | (p[4] >> 1); }

struct Reader {
    Str& vd; Mp4Track& v; Str& ad; Mp4Track& a; int rate;
    Reader(Str& x, Mp4Track& y, Str& z, Mp4Track& w) : vd(x), v(y), ad(z), a(w), rate(0) {}
    void Video(Pes& s) {
        Mp4Sample m;
        m.pos = vd.size(); m.size = (U32)s.buf.size(); m.dts = s.dts; m.cts = (int)(long long)(s.pts - s.dts);
        vd.append(s.buf);
        v.samples.push_back(m);
    }
    void Audio(Pes& s) {
        static const int rates[] = { 96000, 88200, 64000, 48000, 44100, 32000, 24000, 22050, 16000, 12000, 11025, 8000, 7350 };
        const unsigned char* p = (const unsigned char*)s.buf.data(); size_t n = s.buf.size(), i = 0; int k = 0;
        while (i + 7 <= n) {
            if (p[i] != 0xFF || (p[i + 1] & 0xF6) != 0xF0) { i++; continue; }
            size_t len = ((size_t)(p[i + 3] & 3) << 11) | ((size_t)p[i + 4] << 3) | (p[i + 5] >> 5);
            int ri = p[i + 2] >> 2 & 15;
            if (len < 8 || i + len > n || ri > 12) { i++; continue; }
            rate = rates[ri];
            Mp4Sample m;
            m.pos = ad.size(); m.size = (U32)len; m.dts = s.pts + (U64)k * 1024 * 90000 / rate; m.duration = 1024 * 90000 / rate;
            ad.append(s.buf.data() + i, len);
            a.samples.push_back(m);
            i += len; k++;
        }
    }
    void End(Pes& s, bool video) { if (s.on && !s.buf.empty()) { if (video) Video(s); else Audio(s); } s.buf.clear(); s.on = false; }
};
}

bool TsRead(const unsigned char* p, size_t n, Str& vdata, Mp4Track& v, Str& adata, Mp4Track& a, Str& err) {
    Pes pv, pa; int pmt = -1;
    vdata = ""; adata = ""; v = Mp4Track(); a = Mp4Track();
    v.video = true; v.timescale = a.timescale = 90000;
    vdata.reserve(n); adata.reserve(n / 3);
    Reader r(vdata, v, adata, a);
    size_t i = 0;
    while (i < n && !(p[i] == 0x47 && (i + 188 >= n || p[i + 188] == 0x47))) i++;
    if (i + 188 > n) { err = "not a TS piece"; return false; }
    for (; i + 188 <= n; i += 188) {
        const unsigned char* k = p + i;
        if (k[0] != 0x47) { err = "TS out of step"; break; }
        bool start = (k[1] & 0x40) != 0;
        int pid = (k[1] & 31) << 8 | k[2], af = k[3] >> 4 & 3;
        size_t o = 4;
        if (!(af & 1)) continue;
        if (af & 2) o += 1 + k[4];
        if (o >= 188) continue;
        const unsigned char* d = k + o; size_t m = 188 - o;
        if (pid == 0 || pid == pmt) {                          // tables; they fit into one packet here
            if (!start) continue;
            size_t q = 1 + d[0];
            if (q + 12 > m) continue;
            const unsigned char* t = d + q; size_t len = (size_t)(t[1] & 15) << 8 | t[2], end = 3 + len;
            if (end > m - q) end = m - q;
            if (end < 16) continue;
            end -= 4;
            if (pid == 0) { for (size_t x = 8; x + 4 <= end; x += 4) if (t[x] | t[x + 1]) { pmt = (t[x + 2] & 31) << 8 | t[x + 3]; break; } }
            else for (size_t x = 12 + ((size_t)(t[10] & 15) << 8 | t[11]); x + 5 <= end; x += 5 + ((size_t)(t[x + 3] & 15) << 8 | t[x + 4])) {
                int es = (t[x + 1] & 31) << 8 | t[x + 2];
                if (t[x] == 0x1B && pv.pid < 0) pv.pid = es;
                else if (t[x] == 0x0F && pa.pid < 0) pa.pid = es;
            }
            continue;
        }
        Pes* s = pid == pv.pid ? &pv : pid == pa.pid ? &pa : 0;
        if (!s) continue;
        if (start) {
            r.End(*s, s == &pv);
            if (m < 9 || d[0] || d[1] || d[2] != 1) continue;
            size_t h = 9 + d[8];
            if (h > m || !(d[7] & 0x80) || d[8] < 5) continue;
            s->pts = Stamp(d + 9);
            s->dts = (d[7] & 0x40) && d[8] >= 10 ? Stamp(d + 14) : s->pts;
            s->on = true;
            d += h; m -= h;
        }
        if (s->on) s->buf.append((const char*)d, m);
    }
    r.End(pv, true); r.End(pa, false);
    if (v.samples.empty() && a.samples.empty()) { err = "nothing in the TS piece"; return false; }
    for (size_t x = 0; x < v.samples.size(); x++) {
        U64 next = x + 1 < v.samples.size() ? v.samples[x + 1].dts : 0;
        v.samples[x].duration = next > v.samples[x].dts && next - v.samples[x].dts < 900000 ? (U32)(next - v.samples[x].dts) : x ? v.samples[x - 1].duration : 3000;
        v.samples[x].sync = x == 0;
    }
    return true;
}
} // namespace yt
