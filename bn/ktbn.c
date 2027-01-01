#include "ktbn.h"
#include "hb.h"
#include "hb-ot.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

extern const unsigned char ktbn_regular[], ktbn_regular_end[], ktbn_bold[], ktbn_bold_end[];

static const int kEm[4] = { 13, 15, 15, 17 };           /* size of the em square in pixels */
typedef struct { stbtt_fontinfo f; hb_font_t* hb; float scale; int ok; } Face;
static Face faces[4];
static int ready;

typedef struct { short x, y, w, h; unsigned short gid; unsigned char font, used; unsigned char* a; } Glyph;  /* x, y: offset of the picture */
#define GLYPHS 512
static Glyph glyphs[GLYPHS];
static int nglyphs;

#define MAXG 40
typedef struct { unsigned hash; short n, len, width; unsigned char font; char text[90]; struct { unsigned short gid; short x, y; } g[MAXG]; } Word;
#define WORDS 128
static Word* words;                                     /* a small cache: the same titles are measured and drawn often */

static void open_faces(void)
{
    int i;
    ready = 1;
    words = calloc(WORDS, sizeof(Word));
    for (i = 0; i < 4; i++) {
        const unsigned char* d = i >= 2 ? ktbn_bold : ktbn_regular;
        unsigned n = (unsigned)((i >= 2 ? ktbn_bold_end : ktbn_regular_end) - d);
        hb_blob_t* b; hb_face_t* fc; int up;
        if (!stbtt_InitFont(&faces[i].f, d, 0)) continue;
        b = hb_blob_create((const char*)d, n, HB_MEMORY_MODE_READONLY, 0, 0);
        fc = hb_face_create(b, 0);
        up = (int)hb_face_get_upem(fc);
        faces[i].hb = hb_font_create(fc);
        hb_font_set_scale(faces[i].hb, kEm[i] * 64, kEm[i] * 64);
        faces[i].scale = (float)kEm[i] / up;
        hb_blob_destroy(b);
        hb_face_destroy(fc);
        faces[i].ok = words != 0;
    }
}

static const Glyph* glyph(int font, int gid)
{
    unsigned h = (unsigned)(gid * 7 + font * 131) % GLYPHS, k;
    Glyph* g;
    int x0, y0, x1, y1, i;
    for (k = 0; k < GLYPHS; k++) {
        g = &glyphs[(h + k) % GLYPHS];
        if (!g->used) break;
        if (g->gid == gid && g->font == font) return g;
    }
    if (nglyphs > GLYPHS * 3 / 4) {                     /* rarely: start again */
        for (k = 0; k < GLYPHS; k++) free(glyphs[k].a);
        memset(glyphs, 0, sizeof glyphs);
        nglyphs = 0;
        g = &glyphs[h];
    }
    stbtt_GetGlyphBitmapBox(&faces[font].f, gid, faces[font].scale, faces[font].scale, &x0, &y0, &x1, &y1);
    g->gid = (unsigned short)gid; g->font = (unsigned char)font; g->used = 1; nglyphs++;
    g->x = (short)x0; g->y = (short)y0; g->w = (short)(x1 - x0); g->h = (short)(y1 - y0); g->a = 0;
    if (g->w <= 0 || g->h <= 0) { g->w = g->h = 0; return g; }
    g->a = malloc((unsigned)(g->w * g->h));
    if (!g->a) { g->w = g->h = 0; return g; }
    stbtt_MakeGlyphBitmap(&faces[font].f, g->a, g->w, g->h, g->w, faces[font].scale, faces[font].scale, gid);
    for (i = 0; i < g->w * g->h; i++) { int v = g->a[i] * 5 / 4; g->a[i] = (unsigned char)(v > 255 ? 255 : v); }   /* thin strokes a little stronger */
    return g;
}

int ktbn_word(int font, const char* s, int n, int x, int base, KtbnPut put, void* ctx)
{
    unsigned h = 2166136261u + (unsigned)font * 977, i, cnt;
    Word* w;
    int px = 0;
    if (!ready) open_faces();
    if (font < 0 || font > 3 || !faces[font].ok || n <= 0) return 0;
    if (n > (int)sizeof w->text) n = (int)sizeof w->text;
    for (i = 0; i < (unsigned)n; i++) h = (h ^ (unsigned char)s[i]) * 16777619u;
    w = &words[h % WORDS];
    if (w->hash != h || w->len != n || w->font != font || memcmp(w->text, s, (unsigned)n)) {
        hb_buffer_t* b = hb_buffer_create();
        hb_glyph_info_t* gi; hb_glyph_position_t* gp;
        w->hash = h; w->len = (short)n; w->font = (unsigned char)font; w->n = 0;
        memcpy(w->text, s, (unsigned)n);
        hb_buffer_add_utf8(b, s, n, 0, n);
        hb_buffer_set_direction(b, HB_DIRECTION_LTR);
        hb_buffer_set_script(b, HB_SCRIPT_BENGALI);
        hb_shape(faces[font].hb, b, 0, 0);
        gi = hb_buffer_get_glyph_infos(b, &cnt);
        gp = hb_buffer_get_glyph_positions(b, &cnt);
        for (i = 0; i < cnt && w->n < MAXG; i++) {
            w->g[w->n].gid = (unsigned short)gi[i].codepoint;
            w->g[w->n].x = (short)((px + gp[i].x_offset + 32) >> 6);
            w->g[w->n].y = (short)((gp[i].y_offset + 32) >> 6);
            w->n++;
            px += gp[i].x_advance;
        }
        w->width = (short)((px + 63) >> 6);
        hb_buffer_destroy(b);
    }
    if (put) for (i = 0; i < (unsigned)w->n; i++) {
        const Glyph* g = glyph(font, w->g[i].gid);
        if (g->a) put(ctx, x + w->g[i].x + g->x, base - w->g[i].y + g->y, g->w, g->h, g->a);
    }
    return w->width;
}
