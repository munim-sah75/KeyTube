/* The few C library calls FFmpeg needs, on top of two hooks the app provides
   (e72_hook_alloc / e72_hook_free). Everything else is a harmless stub: the decoders
   never open files, read the clock or print. */
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdarg.h>
#include <errno.h>
extern void* e72_hook_alloc(unsigned int n);
extern void e72_hook_free(void* p);

typedef struct { void* base; size_t size; } Hdr;
void* memalign(size_t al, size_t n)
{
    char *b, *p;
    if (al < 16) al = 16;
    b = e72_hook_alloc(n + al + sizeof(Hdr));
    if (!b) return 0;
    p = (char*)(((uintptr_t)b + sizeof(Hdr) + al - 1) & ~(uintptr_t)(al - 1));
    ((Hdr*)p)[-1].base = b; ((Hdr*)p)[-1].size = n;
    return p;
}
int posix_memalign(void** o, size_t al, size_t n) { *o = memalign(al, n); return *o ? 0 : ENOMEM; }
void* malloc(size_t n) { return memalign(16, n); }
void free(void* p) { if (p) e72_hook_free(((Hdr*)p)[-1].base); }
void* calloc(size_t a, size_t b) { void* p = malloc(a * b); if (p) memset(p, 0, a * b); return p; }
void* realloc(void* o, size_t n)
{
    void* p; size_t k;
    if (!o) return malloc(n);
    p = malloc(n);
    if (!p) return 0;
    k = ((Hdr*)o)[-1].size;
    memcpy(p, o, k < n ? k : n);
    free(o);
    return p;
}
static int err_; int* __errno(void) { return &err_; }
void abort(void) { *(volatile int*)0 = 1; for (;;) ; }
int snprintf(char* b, size_t n, const char* f, ...) { (void)f; if (n) *b = 0; return 0; }
int vsnprintf(char* b, size_t n, const char* f, va_list a) { (void)f; (void)a; if (n) *b = 0; return 0; }
int sscanf(const char* s, const char* f, ...) { (void)s; (void)f; return 0; }
int fprintf(void* s, const char* f, ...) { (void)s; (void)f; return 0; }
int fputs(const char* s, void* f) { (void)s; (void)f; return 0; }
double strtod(const char* s, char** e) { if (e) *e = (char*)s; return 0; }
static long long num(const char* s, char** e, int base)
{
    long long v = 0; int neg = 0;
    const char* p = s;
    while (*p == ' ') p++;
    if (*p == '-') { neg = 1; p++; } else if (*p == '+') p++;
    if ((base == 0 || base == 16) && p[0] == '0' && (p[1] | 32) == 'x') { base = 16; p += 2; }
    if (!base) base = 10;
    for (;; p++) {
        int d = *p >= '0' && *p <= '9' ? *p - '0' : (*p | 32) >= 'a' && (*p | 32) <= 'z' ? (*p | 32) - 'a' + 10 : 99;
        if (d >= base) break;
        v = v * base + d;
    }
    if (e) *e = (char*)p;
    return neg ? -v : v;
}
long strtol(const char* s, char** e, int b) { return (long)num(s, e, b); }
unsigned long strtoul(const char* s, char** e, int b) { return (unsigned long)num(s, e, b); }
long long strtoll(const char* s, char** e, int b) { return num(s, e, b); }
char* getenv(const char* n) { (void)n; return 0; }
int fcntl(int a, int b, ...) { (void)a; (void)b; return -1; }
void* fdopen(int a, const char* b) { (void)a; (void)b; return 0; }
int open(const char* a, int b, ...) { (void)a; (void)b; return -1; }
int close(int a) { (void)a; return -1; }
int read(int a, void* b, unsigned n) { (void)a; (void)b; (void)n; return -1; }
int isatty(int a) { (void)a; return 0; }
int mkstemp(char* t) { (void)t; return -1; }
int gettimeofday(void* a, void* b) { (void)b; if (a) memset(a, 0, 8); return 0; }
long clock(void) { return 0; }
long sysconf(int n) { (void)n; return -1; }
int usleep(unsigned u) { (void)u; return 0; }
void* gmtime_r(const void* a, void* b) { (void)a; memset(b, 0, 36); return b; }
void* localtime_r(const void* a, void* b) { (void)a; memset(b, 0, 36); return b; }
long long mktime(void* a) { (void)a; return 0; }
unsigned strftime(char* b, unsigned n, const char* f, const void* t) { (void)f; (void)t; if (n) *b = 0; return 0; }
int __xpg_strerror_r(int e, char* b, size_t n) { (void)e; if (n) *b = 0; return -1; }
static char reent_[1200]; struct _reent* _impure_ptr = (struct _reent*)reent_;
