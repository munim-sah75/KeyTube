/* Bangla text: shapes words with HarfBuzz, draws the letters with stb_truetype. Only the user
   interface thread may call this. */
#ifndef KTBN_H
#define KTBN_H
#ifdef __cplusplus
extern "C" {
#endif
/* a: w x h coverage values 0..255, to be put at x, y (top left) */
typedef void (*KtbnPut)(void* ctx, int x, int y, int w, int h, const unsigned char* a);
/* One word (n bytes of UTF-8). font: 0 small 1 body 2 bold 3 title. Draws it at x on the line `base`
   when put is not 0. Returns its width in pixels. */
int ktbn_word(int font, const char* s, int n, int x, int base, KtbnPut put, void* ctx);
#ifdef __cplusplus
}
#endif
#endif
