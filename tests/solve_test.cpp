// solve_test <player script> <n> [stack KB]: prepares, runs, solves; then the same from the saved form
#include "nfind.h"
#include "../js/ktjs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
extern "C" void* ktjs_hook_alloc(unsigned n) { return malloc(n); }
extern "C" void ktjs_hook_free(void* p) { free(p); }
extern "C" int ktjs_hook_stop(void) { return 0; }
extern "C" long ktjs_hook_now(void) { return time(0); }
extern "C" void ktjs_hook_die(void) { puts("DIED"); exit(9); }
int main(int c, char** v) {
  FILE* f = fopen(v[1], "rb"); fseek(f, 0, 2); long n = ftell(f); rewind(f); char* b = (char*)malloc(n + 1); if (fread(b, 1, n, f) != (size_t)n) return 1; b[n] = 0; fclose(f);
  unsigned stack = (c > 3 ? atoi(v[3]) : 1024) * 1024; char out[200];
  yt::Str e, i; yt::JsPieces P; clock_t t = clock(); bool ok = P.Open(b, n, e, i); printf("info: %s; %ld bytes, %ld ms\n", i.c_str(), n, (long)((clock() - t) / 1000)); if (!ok) { printf("ERROR %s\n", e.c_str()); return 1; }
  KtJs* k = ktjs_open(60 << 20, stack); yt::Str p; yt::Vec<yt::Str> sv; int bad = 0; size_t total = 0, big = 0; t = clock();
  while (P.Next(p)) { const unsigned char* d; unsigned m; int r = ktjs_run(k, p.c_str(), p.size(), &d, &m); if (r) { if (bad++ < 5) printf("piece %d: %s\n", (int)sv.size(), ktjs_error(k)); if (r < -1) return 1; } sv.push_back(yt::Str((const char*)d, m)); total += m; if (p.size() > big) big = p.size(); }
  if (ktjs_n(k, v[2], out, sizeof out)) { printf("ERROR %s\n", ktjs_error(k)); return 1; }
  printf("answer: %s\n", out); printf("%d pieces (largest %d KB), %d with errors, memory %.1f MB, saved form %d KB, %ld ms\n", (int)sv.size(), (int)(big / 1024), bad, ktjs_memory(k) / 1048576.0, (int)(total / 1024), (long)((clock() - t) / 1000)); ktjs_close(k);
  t = clock(); k = ktjs_open(60 << 20, stack); for (size_t j = 0; j < sv.size(); j++) if (ktjs_run_saved(k, (const unsigned char*)sv[j].data(), sv[j].size()) < -1) { printf("ERROR saved: %s\n", ktjs_error(k)); return 1; }
  if (ktjs_n(k, v[2], out, sizeof out)) { printf("ERROR saved: %s\n", ktjs_error(k)); return 1; } printf("answer again: %s, memory %.1f MB, %ld ms\n", out, ktjs_memory(k) / 1048576.0, (long)((clock() - t) / 1000)); ktjs_close(k); return 0; }
