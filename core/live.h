// Live channels: HLS playlists (m3u8), MPEG-TS pieces, and the sequence numbers of YouTube's
// "adaptive" live pieces. Portable C++98, no STL.
#ifndef KT_LIVE_H
#define KT_LIVE_H
#include "mp4.h"
namespace yt {
// Master list -> address of the best H.264 variant not higher than maxH (else the lowest). info: for the log.
bool HlsPick(const Str& body, const Str& base, int maxH, Str& url, int& w, int& h, Str& info);
struct HlsSeg { long seq; int ms; bool jump; Str url; HlsSeg() : seq(0), ms(0), jump(false) {} };   // jump: times start anew here
struct HlsList { int targetMs; bool ended; Vec<HlsSeg> segs; HlsList() : targetMs(5000), ended(false) {} };
bool HlsRead(const Str& body, const Str& base, HlsList& out);
// One MPEG-TS piece with H.264 and AAC (ADTS). Samples are whole pictures (start codes) and single
// ADTS frames; positions point into vdata / adata; times are 90 kHz in dts and cts.
bool TsRead(const unsigned char* p, size_t n, Str& vdata, Mp4Track& v, Str& adata, Mp4Track& a, Str& err);
// "Sequence-Number: 123" from the emsg box of a live piece; -1 when there is none
long LiveSeqOf(const unsigned char* p, size_t n);
}
#endif
