/* The C library calls QuickJS needs on the phone. Memory comes from ktjs.c; no files, no printing. */
#include <stddef.h>
#include <stdint.h>
#include <stdarg.h>
#include <string.h>
#include "ktjs.h"
void* pvPortMalloc(size_t n) { return ktjs_hook_alloc((unsigned)n); }
void vPortFree(void* p) { if (p) ktjs_hook_free(p); }
void* malloc(size_t n) { size_t* p = ktjs_hook_alloc((unsigned)n + 8); if (!p) return 0; *p = n; return p + 2; }
void free(void* p) { if (p) ktjs_hook_free((size_t*)p - 2); }
void* realloc(void* o, size_t n)
{
    void* p = malloc(n);
    if (p && o) { size_t k = ((size_t*)o)[-2]; memcpy(p, o, k < n ? k : n); free(o); }
    return p;
}
static int err_; int* __errno(void) { return &err_; }
void ktjs_hook_die(void);
void abort(void) { for (;;) ktjs_hook_die(); }
void __assert_func(const char* f, int l, const char* a, const char* e) { (void)f; (void)l; (void)a; (void)e; abort(); }
int vsnprintf(char* b, size_t cap, const char* f, va_list a)
{
    size_t n = 0;
    #define OUT(c) do { if (n + 1 < cap) b[n] = (c); n++; } while (0)
    for (; *f; f++) {
        int zero = 0, width = 0, prec = -1, lng = 0, left = 0;
        char t[24]; int k = 0, neg = 0; unsigned long long v = 0; unsigned base = 10;
        if (*f != '%') { OUT(*f); continue; }
        f++;
        for (;; f++) { if (*f == '0') zero = 1; else if (*f == '-') left = 1; else break; }
        if (*f == '*') { width = va_arg(a, int); f++; } else while (*f >= '0' && *f <= '9') width = width * 10 + *f++ - '0';
        if (*f == '.') { f++; prec = 0; if (*f == '*') { prec = va_arg(a, int); f++; } else while (*f >= '0' && *f <= '9') prec = prec * 10 + *f++ - '0'; }
        for (;; f++) { if (*f == 'l') lng++; else if (*f == 'z' || *f == 't') ; else if (*f == 'j') lng = 2; else break; }
        if (*f == 's') {
            const char* s = va_arg(a, const char*); int l = 0;
            if (!s) s = "";
            while ((prec < 0 || l < prec) && s[l]) l++;
            if (!left) for (; width > l; width--) OUT(' ');
            for (k = 0; k < l; k++) OUT(s[k]);
            for (; width > l; width--) OUT(' ');
            continue;
        }
        if (*f == 'c') { OUT((char)va_arg(a, int)); continue; }
        if (*f == '%') { OUT('%'); continue; }
        if (*f == 'd' || *f == 'i') { long long s = lng > 1 ? va_arg(a, long long) : va_arg(a, int); neg = s < 0; v = neg ? -(unsigned long long)s : (unsigned long long)s; }
        else if (*f == 'u' || *f == 'x' || *f == 'X') { v = lng > 1 ? va_arg(a, unsigned long long) : va_arg(a, unsigned); if (*f != 'u') base = 16; }
        else if (*f == 'p') { v = (uintptr_t)va_arg(a, void*); base = 16; }
        else { if (!*f) break; OUT('?'); continue; }
        do { t[k++] = "0123456789abcdef"[v % base]; v /= base; } while (v && k < 22);
        while (k < prec && k < 22) t[k++] = '0';
        if (neg && zero) { OUT('-'); width--; }
        if (!left) for (; width > k + (neg && !zero); width--) OUT(zero ? '0' : ' ');
        if (neg && !zero) { OUT('-'); width--; }
        while (k) OUT(t[--k]);
    }
    if (cap) b[n < cap ? n : cap - 1] = 0;
    return (int)n;
}
int snprintf(char* b, size_t n, const char* f, ...) { va_list a; int r; va_start(a, f); r = vsnprintf(b, n, f, a); va_end(a); return r; }
int printf(const char* f, ...) { (void)f; return 0; }
int fprintf(void* s, const char* f, ...) { (void)s; (void)f; return 0; }
int vfprintf(void* s, const char* f, va_list a) { (void)s; (void)f; (void)a; return 0; }
int putchar(int c) { return c; }
int puts(const char* s) { (void)s; return 0; }
int fputc(int c, void* f) { (void)f; return c; }
size_t fwrite(const void* p, size_t a, size_t b, void* f) { (void)p; (void)a; (void)f; return b; }
double strtod(const char* s, char** e) { if (e) *e = (char*)s; return 0; }
/* newlib: struct timeval { 64-bit seconds; long microseconds }. Clock in UTC; local time = UTC. */
int gettimeofday(void* t, void* z) { (void)z; if (t) { memset(t, 0, 16); *(int64_t*)t = ktjs_hook_now(); } return 0; }
void* gmtime_r(const void* a, void* b) { (void)a; memset(b, 0, 36); return b; }
void* localtime_r(const void* a, void* b) { (void)a; memset(b, 0, 36); return b; }
long long mktime(void* a) { (void)a; return 0; }
