#include "ktjs.h"
#include "quickjs.h"
#include <string.h>
#include <stdint.h>

/* Memory: size classes with free lists over 256 KB pieces. Symbian's own heap walks one long list
   for every freed cell, far too slow for the hundreds of thousands of small cells made here. */
#define PIECE (256 * 1024)
#define SMALL 1024
#define BIG 0x80000000u
typedef struct Cell { struct Cell* next; } Cell;
typedef struct Piece { struct Piece* next; struct Piece* prev; uint32_t size, pad; } Piece;  /* 16 bytes on the phone */
struct KtJs {
    Cell* lists[SMALL / 16 + 1];
    Cell* mid[8];                        /* 2K 4K 8K ... 128K */
    Piece* pieces; Piece* big;
    char* at; char* end;
    size_t used, peak, max;
    JSRuntime* rt; JSContext* cx;
    uint8_t* bc; size_t bcn;
    char err[200];
};
/* 8 bytes before each cell: its usable size (BIG: own piece) */
typedef struct { uint32_t size, pad; } Head;

static Piece* piece(KtJs* k, Piece** list, size_t n)
{
    Piece* p;
    if (k->used + n > k->max || n > 0x7fffffff) return 0;
    p = ktjs_hook_alloc((unsigned)n);
    if (!p) return 0;
    p->size = (uint32_t)n; p->prev = 0; p->next = *list;
    if (*list) (*list)->prev = p;
    *list = p;
    k->used += n;
    if (k->used > k->peak) k->peak = k->used;
    return p;
}
static void* get(KtJs* k, size_t n)
{
    Cell** list; size_t cell; Head* h;
    if (!n) return 0;
    if (n <= SMALL) { cell = (n + 15) & ~(size_t)15; list = &k->lists[cell / 16]; }
    else {
        int c = 0;
        for (cell = 2048; cell < n && c < 7; c++) cell *= 2;
        if (n > cell || cell > PIECE / 4) {              /* its own piece */
            Piece* p = piece(k, &k->big, (n + sizeof(Piece) + sizeof(Head) + 4095) & ~(size_t)4095);
            if (!p) return 0;
            h = (Head*)(p + 1); h->size = (uint32_t)(p->size - sizeof(Piece) - sizeof(Head)) | BIG;
            return h + 1;
        }
        list = &k->mid[c];
    }
    if (*list) { Cell* f = *list; *list = f->next; return f; }
    if ((size_t)(k->end - k->at) < cell + sizeof(Head)) {
        Piece* p;
        size_t left = (size_t)(k->end - k->at);          /* use up the rest as small cells */
        while (left >= 16 + sizeof(Head)) {
            size_t c = left - sizeof(Head); if (c > SMALL) c = SMALL; c &= ~(size_t)15;
            h = (Head*)k->at; h->size = (uint32_t)c;
            ((Cell*)(h + 1))->next = k->lists[c / 16]; k->lists[c / 16] = (Cell*)(h + 1);
            k->at += c + sizeof(Head); left -= c + sizeof(Head);
        }
        p = piece(k, &k->pieces, PIECE);
        if (!p) return 0;
        k->at = (char*)(p + 1); k->end = (char*)p + PIECE;
    }
    h = (Head*)k->at; h->size = (uint32_t)cell; k->at += cell + sizeof(Head);
    return h + 1;
}
static size_t room(const void* p) { return p ? ((const Head*)p)[-1].size & ~BIG : 0; }
static void put(KtJs* k, void* v)
{
    Head* h; uint32_t n;
    if (!v) return;
    h = (Head*)v - 1; n = h->size;
    if (n & BIG) {
        Piece* p = (Piece*)h - 1;
        if (p->prev) p->prev->next = p->next; else k->big = p->next;
        if (p->next) p->next->prev = p->prev;
        k->used -= p->size;
        ktjs_hook_free(p);
    } else if (n <= SMALL) { ((Cell*)v)->next = k->lists[n / 16]; k->lists[n / 16] = v; }
    else { int c = 0; size_t s = 2048; while (s < n) { s *= 2; c++; } ((Cell*)v)->next = k->mid[c]; k->mid[c] = v; }
}
static void* m_alloc(void* o, size_t n) { return get(o, n); }
static void* m_calloc(void* o, size_t a, size_t b) { void* p; if (b && a > SIZE_MAX / b) return 0; p = get(o, a * b); if (p) memset(p, 0, a * b); return p; }
static void m_free(void* o, void* p) { put(o, p); }
static void* m_realloc(void* o, void* p, size_t n)
{
    void* q; size_t r;
    if (!p) return get(o, n);
    if (!n) { put(o, p); return 0; }
    r = room(p);
    if (n <= r && (r <= 64 || n > r / 4)) return p;
    q = get(o, n);
    if (!q) return n <= r ? p : 0;
    memcpy(q, p, r < n ? r : n);
    put(o, p);
    return q;
}
static const JSMallocFunctions fns = { m_calloc, m_alloc, m_free, m_realloc, room };

/* the phone has no source of real random numbers here; none of this needs to be secret */
static int rnd(void* o, uint8_t* b, size_t n) { uint32_t x = (uint32_t)ktjs_hook_now() * 2654435761u + 7; uint8_t* p = b; (void)o; while (n--) { x ^= x << 13; x ^= x >> 17; x ^= x << 5; *p++ = (uint8_t)(x >> 11); } return 0; }
static int64_t clk(void* o) { (void)o; return (int64_t)ktjs_hook_now() * 1000000000; }
static int tz(void* o, int64_t t) { (void)o; (void)t; return 0; }
static int stopper(JSContext* c, void* o) { (void)c; (void)o; return ktjs_hook_stop(); }
static int fail(KtJs* k, const char* where)
{
    JSValue e = JS_GetException(k->cx);
    const char* s = JS_ToCString(k->cx, e);
    size_t n = strlen(where), m = s ? strlen(s) : 0;
    if (n > 40) n = 40;
    if (m > sizeof k->err - n - 3) m = sizeof k->err - n - 3;
    memcpy(k->err, where, n); k->err[n++] = ':'; k->err[n++] = ' ';
    if (m) memcpy(k->err + n, s, m);
    k->err[n + m] = 0;
    if (s) JS_FreeCString(k->cx, s);
    JS_FreeValue(k->cx, e);
    return -1;
}
KtJs* ktjs_open(unsigned int max, unsigned int stack)
{
    JSRuntimeOptions op;
    KtJs* k = ktjs_hook_alloc(sizeof *k);
    if (!k) return 0;
    memset(k, 0, sizeof *k);
    k->max = max;
    memset(&op, 0, sizeof op);
    op.version = JS_RUNTIME_OPTIONS_VERSION;
    op.malloc_functions = &fns; op.malloc_opaque = k;
    op.random_bytes = rnd; op.realtime_clock = clk; op.monotonic_clock = clk; op.timezone_offset = tz;
    k->rt = JS_NewRuntime3(&op);
    if (!k->rt) { ktjs_close(k); return 0; }
    JS_SetMaxStackSize(k->rt, stack);
    JS_SetGCThreshold(k->rt, (size_t)-1);      /* everything is thrown away at the end */
    JS_SetInterruptHandler(k->rt, stopper, k);
    k->cx = JS_NewContext(k->rt);
    if (!k->cx) { ktjs_close(k); return 0; }
    return k;
}
void ktjs_close(KtJs* k)                                 /* everything goes at once; no need to tidy up inside */
{
    Piece *p, *q;
    if (!k) return;
    for (p = k->pieces; p; p = q) { q = p->next; ktjs_hook_free(p); }
    for (p = k->big; p; p = q) { q = p->next; ktjs_hook_free(p); }
    ktjs_hook_free(k);
}
static int go(KtJs* k, JSValue f)
{
    JSValue v = JS_EvalFunction(k->cx, f);
    if (JS_IsException(v)) return fail(k, "script");
    JS_FreeValue(k->cx, v);
    return 0;
}
int ktjs_run(KtJs* k, const char* s, unsigned int n, const unsigned char** save, unsigned int* saved)
{
    JSValue f;
    if (k->bc) { js_free(k->cx, k->bc); k->bc = 0; }
    f = JS_Eval(k->cx, s, n, "p", JS_EVAL_TYPE_GLOBAL | JS_EVAL_FLAG_COMPILE_ONLY);
    if (JS_IsException(f)) { fail(k, "compile"); return -2; }
    if (save) {
        k->bc = JS_WriteObject(k->cx, &k->bcn, f, JS_WRITE_OBJ_BYTECODE | JS_WRITE_OBJ_STRIP_SOURCE | JS_WRITE_OBJ_STRIP_DEBUG);
        if (!k->bc) { JS_FreeValue(k->cx, f); fail(k, "save"); return -2; }
        *save = k->bc; *saved = (unsigned)k->bcn;
    }
    return go(k, f);
}
int ktjs_run_saved(KtJs* k, const unsigned char* d, unsigned int n)
{
    JSValue f = JS_ReadObject(k->cx, d, n, JS_READ_OBJ_BYTECODE);
    if (JS_IsException(f)) { fail(k, "saved"); return -2; }
    return go(k, f);
}
int ktjs_n(KtJs* k, const char* text, char* out, unsigned int cap)
{
    JSValue g = JS_GetGlobalObject(k->cx), r = JS_GetPropertyStr(k->cx, g, "_result"), a = JS_NewString(k->cx, text), v;
    JSAtom at = JS_NewAtom(k->cx, "n");
    const char* s; size_t n;
    v = JS_Invoke(k->cx, r, at, 1, &a);
    JS_FreeAtom(k->cx, at); JS_FreeValue(k->cx, a); JS_FreeValue(k->cx, r); JS_FreeValue(k->cx, g);
    if (JS_IsException(v)) return fail(k, "solve");
    s = JS_ToCString(k->cx, v);
    n = s ? strlen(s) : 0;
    if (!n || n + 1 > cap) { strcpy(k->err, "strange answer"); return -1; }
    memcpy(out, s, n + 1);
    JS_FreeCString(k->cx, s); JS_FreeValue(k->cx, v);
    return 0;
}
const char* ktjs_error(KtJs* k) { return k->err; }
unsigned int ktjs_memory(KtJs* k) { return (unsigned)k->peak; }
