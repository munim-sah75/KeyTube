/* Small C wrapper around FFmpeg's H.264 and fixed-point AAC decoders (LGPL 2.1+). */
#ifndef E72CODEC_H
#define E72CODEC_H
#ifdef __cplusplus
extern "C" {
#endif
typedef struct E72Video E72Video;
typedef struct E72Audio E72Audio;
typedef struct {
    const unsigned char *y, *u, *v;   /* valid until the next call on this decoder */
    int ystride, cstride, width, height;
    int pts_ms;
} E72Frame;

/* avcc: body of the avcC box, or NULL, 0 for a stream with start codes (live TS). NULL on failure. */
E72Video* e72v_open(const unsigned char* avcc, int len);
void e72v_close(E72Video*);
void e72v_flush(E72Video*);
/* 0 = all frames, 1 = no deblocking on B-frames, 2 = no deblocking, 3 = also drop B-frames.
   + 8: this picture will not be shown, leave it out if no other needs it */
void e72v_speed(E72Video*, int level);
/* One access unit (length-prefixed NALs, needs 64 readable bytes after len). data NULL = drain.
   Returns 1 when out holds a picture, 0 when more input is needed, <0 on error. */
int e72v_decode(E72Video*, const unsigned char* data, int len, int pts_ms, E72Frame* out);

/* asc: AudioSpecificConfig. */
E72Audio* e72a_open(const unsigned char* asc, int len);
void e72a_close(E72Audio*);
void e72a_flush(E72Audio*);
/* Returns samples per channel written as interleaved 16-bit stereo (max 2048*2 shorts), <0 on error. */
int e72a_decode(E72Audio*, const unsigned char* data, int len, short* pcm, int* rate);

/* YUV420 to RGB565 / RGB32 with nearest scaling to dw x dh. */
void e72_blit16(const E72Frame*, unsigned short* dst, int dstride_bytes, int dw, int dh);
void e72_blit32(const E72Frame*, unsigned int* dst, int dstride_bytes, int dw, int dh);
#ifdef __cplusplus
}
#endif
#endif
