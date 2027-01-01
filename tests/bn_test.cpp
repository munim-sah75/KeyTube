// The phone's Bangla code in an ARM11 emulator: prints a checksum of all pictures; small stack as on the phone
#include "bntext.h"
#include "../bn/ktbn.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <time.h>
extern "C" void* e72_hook_alloc(unsigned n) { return malloc(n); }
extern "C" void e72_hook_free(void* p) { free(p); }
static unsigned sum, pics; static void put(void*, int x, int y, int w, int h, const unsigned char* a) { pics++; sum = sum * 31 + x * 7 + y; for (int i = 0; i < w * h; i++) sum = sum * 16777619u + a[i]; }
static const char* T[] = { "নোকিয়া ই৭২ দিয়ে ইউটিউব দেখা যায়! | Nokia E72", "শিক্ষা মন্ত্রণালয়ের নতুন সিদ্ধান্ত, পরীক্ষা কবে?", "ক্রিকেট: বাংলাদেশ বনাম শ্রীলঙ্কা, দুর্দান্ত জয়", "রবীন্দ্রসঙ্গীত: আমার সোনার বাংলা", "ঈদের বিশেষ রান্না: কাচ্চি বিরিয়ানি রেসিপি ও টিপস। স্ত্রী ঐতিহ্য জ্ঞান ঋণ উচ্ছ্বাস" };
static void* go(void*) { int w = 0; for (int r = 0; r < 3; r++) for (int f = 0; f < 4; f++) for (int t = 0; t < 5; t++) { yt::Str s(T[t]); for (size_t i = 0; i < s.size();) { bool bn; size_t e = yt::NextRun(s, i, bn); if (bn) w += ktbn_word(f, s.data() + i, e - i, w % 300, 20, put, 0); i = e; } }
  // broken text must not hurt
  srand(3); for (int k = 0; k < 20000; k++) { char b[100]; int n = 0, c = 1 + rand() % 30; while (c--) { b[n++] = (char)0xE0; b[n++] = (char)(0xA6 + rand() % 2); b[n++] = (char)(0x80 + rand() % 64); } if (rand() % 9 == 0) n -= rand() % 3; ktbn_word(rand() % 4, b, n, 0, 0, k % 4 ? 0 : put, 0); }
  printf("width %d, pictures %u, checksum %08x\n", w, pics, sum); return 0; }
int main() { pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 40 << 10); pthread_t t; pthread_create(&t, &a, go, 0); pthread_join(t, 0); return 0; }
