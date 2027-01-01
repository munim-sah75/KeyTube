// lists top-level statement ends of any script, to compare with a real JavaScript parser
#include "../core/nfind.cpp"
int main(int, char** v) { FILE* f = fopen(v[1], "rb"); fseek(f, 0, 2); long n = ftell(f); rewind(f); char* b = (char*)malloc(n + 1); if (fread(b, 1, n, f) != (size_t)n) return 1; b[n] = 0;
  yt::Lex L(b, n); int pos = 0; for (;;) { L.Start(pos); if (L.Peek().t == yt::TEnd) break; if (!L.Stmt()) { printf("FAIL at %d: %.80s\n", L.at, b + pos); return 1; } pos = L.v[L.v.size() - 1].p + L.v[L.v.size() - 1].n; printf("%d %d\n", L.v[0].p, pos); } return 0; }
