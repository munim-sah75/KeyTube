#include "e72codec.h"
#include "libavcodec/avcodec.h"
#include "libavutil/mem.h"
#include "libavutil/opt.h"
#include <string.h>

extern AVCodec ff_h264_decoder, ff_aac_fixed_decoder;

struct E72Video { AVCodecContext* c; AVFrame* f; AVPacket* p; };
struct E72Audio { AVCodecContext* c; AVFrame* f; AVPacket* p; };

static AVCodecContext* open_ctx(AVCodec* codec, const unsigned char* extra, int len)
{
    AVCodecContext* c = avcodec_alloc_context3(codec);
    if (!c) return 0;
    c->extradata = av_mallocz(len + AV_INPUT_BUFFER_PADDING_SIZE);
    if (!c->extradata) { avcodec_free_context(&c); return 0; }
    memcpy(c->extradata, extra, len);
    c->extradata_size = len;
    c->thread_count = 1;
    c->flags2 |= AV_CODEC_FLAG2_FAST;
    if (avcodec_open2(c, codec, 0) < 0) { avcodec_free_context(&c); return 0; }
    return c;
}

E72Video* e72v_open(const unsigned char* avcc, int len)
{
    E72Video* v = av_mallocz(sizeof *v);
    if (!v) return 0;
    v->c = open_ctx(&ff_h264_decoder, avcc, len);
    v->f = av_frame_alloc();
    v->p = av_packet_alloc();
    if (!v->c || !v->f || !v->p) { e72v_close(v); return 0; }
    return v;
}
void e72v_close(E72Video* v)
{
    if (!v) return;
    av_packet_free(&v->p); av_frame_free(&v->f); avcodec_free_context(&v->c); av_free(v);
}
void e72v_flush(E72Video* v) { if (v) { av_frame_unref(v->f); avcodec_flush_buffers(v->c); } }
void e72v_speed(E72Video* v, int l)
{
    int hide = l & 8; l &= 7;
    v->c->skip_loop_filter = l >= 2 ? AVDISCARD_ALL : l == 1 ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
    v->c->skip_frame = l >= 3 || hide ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
}
int e72v_decode(E72Video* v, const unsigned char* data, int len, int pts, E72Frame* o)
{
    int r;
    if (data) {
        v->p->data = (uint8_t*)data; v->p->size = len; v->p->pts = pts;
        r = avcodec_send_packet(v->c, v->p);
    } else r = avcodec_send_packet(v->c, 0);
    if (r < 0 && r != AVERROR_EOF && r != AVERROR(EAGAIN)) return r;
    r = avcodec_receive_frame(v->c, v->f);
    if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) return 0;
    if (r < 0) return r;
    o->y = v->f->data[0]; o->u = v->f->data[1]; o->v = v->f->data[2];
    o->ystride = v->f->linesize[0]; o->cstride = v->f->linesize[1];
    o->width = v->f->width; o->height = v->f->height; o->pts_ms = (int)v->f->pts;
    return 1;
}

E72Audio* e72a_open(const unsigned char* asc, int len)
{
    E72Audio* a = av_mallocz(sizeof *a);
    if (!a) return 0;
    a->c = open_ctx(&ff_aac_fixed_decoder, asc, len);
    a->f = av_frame_alloc();
    a->p = av_packet_alloc();
    if (!a->c || !a->f || !a->p) { e72a_close(a); return 0; }
    return a;
}
void e72a_close(E72Audio* a)
{
    if (!a) return;
    av_packet_free(&a->p); av_frame_free(&a->f); avcodec_free_context(&a->c); av_free(a);
}
void e72a_flush(E72Audio* a) { if (a) avcodec_flush_buffers(a->c); }
static short clip32(int s) { s = (s >> 16) + ((s >> 15) & 1); return s > 32767 ? 32767 : (short)s; }
int e72a_decode(E72Audio* a, const unsigned char* data, int len, short* pcm, int* rate)
{
    int r, i, n;
    const int *l, *rr;
    a->p->data = (uint8_t*)data; a->p->size = len;
    r = avcodec_send_packet(a->c, a->p);
    if (r < 0) return r;
    r = avcodec_receive_frame(a->c, a->f);
    if (r == AVERROR(EAGAIN)) return 0;
    if (r < 0) return r;
    n = a->f->nb_samples;
    if (n > 2048 || a->f->format != AV_SAMPLE_FMT_S32P) return -1;
    *rate = a->f->sample_rate;
    l = (const int*)a->f->data[0];
    rr = a->f->channels > 1 ? (const int*)a->f->data[1] : l;
    for (i = 0; i < n; i++) { *pcm++ = clip32(l[i]); *pcm++ = clip32(rr[i]); }
    return n;
}

/* ---- colour conversion: BT.601 limited range. Per chroma pair three table pointers are set up, so a
   pixel costs three loads and two ORs. Rows that repeat (upscaling) are copied. ---- */
#define OFS 384
static unsigned int R32[1024], G32[1024], B32[1024];
static unsigned short R16[1024], G16[1024], B16[1024];
static short tRV[256], tGU[256], tGV[256], tBU[256];
static int ready;
static void init(void)
{
    int i;
    for (i = 0; i < 1024; i++) {
        int l = i - OFS, v;
        /* index = luma byte + chroma offset; luma is expanded here */
        v = ((l - 16) * 298 + 128) >> 8;
        v = v < 0 ? 0 : v > 255 ? 255 : v;
        R32[i] = 0xff000000u | (v << 16); G32[i] = v << 8; B32[i] = v;
        R16[i] = (v & 0xf8) << 8; G16[i] = (v & 0xfc) << 3; B16[i] = v >> 3;
    }
    /* chroma offsets in luma units (x 256/298) */
    for (i = 0; i < 256; i++) {
        tRV[i] = (short)(((i - 128) * 351) >> 8);
        tGU[i] = (short)(((i - 128) * -86) >> 8);
        tGV[i] = (short)(((i - 128) * -179) >> 8);
        tBU[i] = (short)(((i - 128) * 443) >> 8);
    }
    ready = 1;
}
#define BLIT(NAME, TYPE, TR, TG, TB) \
void NAME(const E72Frame* f, TYPE* dst, int stride, int dw, int dh) \
{ \
    unsigned int sx = (f->width << 16) / dw, sy = (f->height << 16) / dh, y; \
    int lastrow = -1; \
    if (!ready) init(); \
    for (y = 0; y < (unsigned)dh; y++) { \
        unsigned int py = (y * sy) >> 16, px = 0; \
        const unsigned char *Y = f->y + py * f->ystride, *U = f->u + (py >> 1) * f->cstride, *V = f->v + (py >> 1) * f->cstride; \
        TYPE* d = (TYPE*)((unsigned char*)dst + y * stride), *e = d + dw; \
        unsigned int last = ~0u; \
        const TYPE *r = TR, *g = TG, *b = TB; \
        if ((int)py == lastrow) { memcpy(d, (unsigned char*)d - stride, dw * sizeof(TYPE)); continue; } \
        lastrow = py; \
        while (d < e) { \
            unsigned int ix = px >> 16, l; \
            px += sx; l = Y[ix]; ix >>= 1; \
            if (ix != last) { \
                int u = U[ix], v = V[ix]; \
                last = ix; r = TR + OFS + tRV[v]; g = TG + OFS + tGU[u] + tGV[v]; b = TB + OFS + tBU[u]; \
            } \
            *d++ = (TYPE)(r[l] | g[l] | b[l]); \
        } \
    } \
}
BLIT(e72_blit16, unsigned short, R16, G16, B16)
BLIT(e72_blit32, unsigned int, R32, G32, B32)
