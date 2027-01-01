/* KeyTube: the few calls the app needs from QuickJS. One engine = one private memory area. */
#ifndef KTJS_H
#define KTJS_H
#ifdef __cplusplus
extern "C" {
#endif
/* given by the app: big pieces of memory (32 KB and more); stop() != 0 ends a running script */
void* ktjs_hook_alloc(unsigned int n);
void ktjs_hook_free(void* p);
int ktjs_hook_stop(void);
long ktjs_hook_now(void);              /* seconds since 1970, UTC */
void ktjs_hook_die(void);              /* must not return: ends the engine's thread */
typedef struct KtJs KtJs;
KtJs* ktjs_open(unsigned int max_memory, unsigned int stack);
void ktjs_close(KtJs* k);
/* Runs one piece of script (s[n] must be 0). 0 = good, -1 = it threw an error, -2 = out of memory or
   not readable. *save (if save is not 0): its compiled form for ktjs_run_saved, valid until the next call. */
int ktjs_run(KtJs* k, const char* s, unsigned int n, const unsigned char** save, unsigned int* saved);
int ktjs_run_saved(KtJs* k, const unsigned char* data, unsigned int n);
/* _result.n(text). 0 = good */
int ktjs_n(KtJs* k, const char* text, char* out, unsigned int cap);
const char* ktjs_error(KtJs* k);
unsigned int ktjs_memory(KtJs* k);       /* most memory used so far, bytes */
#ifdef __cplusplus
}
#endif
#endif
