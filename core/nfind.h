// Prepares YouTube's player script so that a small JavaScript engine can compute the "n" value of
// film links. Same method as yt-dlp/ejs (Unlicense), but instead of building a syntax tree
// (about 180 MB) it walks over the text, and it gives the script to the engine in small pieces,
// so it fits a 2009 phone. Portable C++98, no STL.
#ifndef KT_NFIND_H
#define KT_NFIND_H
#include "ytstr.h"
namespace yt {
class JsPieces {
public:
    // js: the script, n bytes. It is changed (parts that are not needed become spaces) and must stay
    // until the last piece is taken. false: err says why. info: one line for the log.
    bool Open(char* js, size_t n, Str& err, Str& info);
    // Run every piece in this order as a script of its own. An error in one piece is no reason to stop.
    // After the last one, _result.n(text) solves (several answers: separated by a space);
    // "s:" + text solves the signature of a locked link instead.
    bool Next(Str& piece);
private:
    struct St { int a, b; bool fn; St() : a(0), b(0), fn(false) {} };
    const char* js_; Vec<St> st_; Str vars_, tail_; bool strict_; int step_; size_t at_;
};
}
#endif
