// Splits a text into Bangla words and everything else (the phone has no Bangla letters of its own).
#ifndef KT_BNTEXT_H
#define KT_BNTEXT_H
#include "ytstr.h"
namespace yt {
inline bool BnAt(const char* s, size_t n, size_t i) {      // U+0980..09FF, the danda U+0964/65
    if (i + 2 >= n || (unsigned char)s[i] != 0xE0) return false;
    unsigned char b = s[i + 1], c = s[i + 2];
    return b == 0xA6 || b == 0xA7 || (b == 0xA5 && (c == 0xA4 || c == 0xA5));
}
inline bool HasBn(const Str& s) { for (size_t i = 0; i + 2 < s.size(); i++) if ((unsigned char)s[i] == 0xE0 && BnAt(s.data(), s.size(), i)) return true; return false; }
// The run that starts at i: returns its end; bn: a Bangla word.
inline size_t NextRun(const Str& t, size_t i, bool& bn) {
    const char* s = t.data(); size_t n = t.size();
    bn = BnAt(s, n, i);
    while (i < n) {
        if (BnAt(s, n, i)) { if (!bn) break; i += 3; continue; }
        // ZWNJ, ZWJ (U+200C, U+200D) belong to the word they stand in
        if (bn && i + 2 < n && (unsigned char)s[i] == 0xE2 && (unsigned char)s[i + 1] == 0x80 && ((unsigned char)s[i + 2] == 0x8C || (unsigned char)s[i + 2] == 0x8D)) { i += 3; continue; }
        if (bn) break;
        i++;
    }
    return i;
}
}
#endif
