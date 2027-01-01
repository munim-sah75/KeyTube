// host/qemu test: decode YouTube-style fragmented MP4 files with the phone's own parser + decoders
#include "e72codec.h"
#include "mp4.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
using namespace yt;
struct F : Mp4Source { FILE* f; U64 n; F(const char* p){ f=fopen(p,"rb"); fseek(f,0,SEEK_END); n=ftell(f);} U64 Size(){return n;} bool ReadAt(U64 p,void*b,size_t l){ fseek(f,(long)p,SEEK_SET); return fread(b,1,l,f)==l; } };
static double now(){ timespec t; clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&t); return t.tv_sec+t.tv_nsec/1e9; }
int main(int c, char** v){
  F s(v[1]); Mp4Track t; Str e; if(!Mp4ReadFragmented(s,t,e)){ printf("mp4: %s\n",e.c_str()); return 1; }
  int speed = c>3?atoi(v[3]):0, blit = c>4?atoi(v[4]):0; FILE* out = strcmp(v[2],"-")?fopen(v[2],"wb"):0;
  unsigned char* b=(unsigned char*)malloc(1<<20); double t0=now(); int n=0;
  if(t.video){ size_t p=t.stsd.find("avcC"); int al=((unsigned char)t.stsd[p-4]<<24)|((unsigned char)t.stsd[p-3]<<16)|((unsigned char)t.stsd[p-2]<<8)|(unsigned char)t.stsd[p-1];
    E72Video* d=e72v_open((const unsigned char*)t.stsd.data()+p+4,al-8); if(!d){puts("open");return 1;} e72v_speed(d,speed);
    unsigned int* fb=(unsigned int*)malloc(320*240*4); E72Frame f; size_t i=0; int last=-1, bad=0;
    for(;;){ int r; if(i<t.samples.size()){ s.ReadAt(t.samples[i].pos,b,t.samples[i].size); memset(b+t.samples[i].size,0,64); r=e72v_decode(d,b,t.samples[i].size,(int)Mp4SampleMs(t,i),&f); i++; } else { r=e72v_decode(d,0,0,0,&f); if(r<=0)break; }
      if(r<0) bad++; if(r==1){ n++; if(f.pts_ms<=last) bad++; last=f.pts_ms; if(blit) e72_blit32(&f,fb,320*4,320,320*f.height/f.width);
        if(out){ for(int y=0;y<f.height;y++)fwrite(f.y+y*f.ystride,1,f.width,out); for(int y=0;y<f.height/2;y++)fwrite(f.u+y*f.cstride,1,f.width/2,out); for(int y=0;y<f.height/2;y++)fwrite(f.v+y*f.cstride,1,f.width/2,out);} } }
    printf("video %dx%d in=%d out=%d bad=%d ms=%d cpu=%.2f\n",f.width,f.height,(int)t.samples.size(),n,bad,(int)Mp4EndMs(t),now()-t0); e72v_close(d);
  } else { size_t p=t.stsd.find("esds"); const unsigned char* q=(const unsigned char*)t.stsd.data(); size_t k=p; while(k+2<t.stsd.size()&&q[k]!=0x05)k++; k++; while(q[k]&0x80)k++; int al=q[k++];
    E72Audio* d=e72a_open(q+k,al); if(!d){puts("aopen");return 1;} short pcm[4096]; int rate=0; long tot=0;
    for(size_t i=0;i<t.samples.size();i++){ s.ReadAt(t.samples[i].pos,b,t.samples[i].size); memset(b+t.samples[i].size,0,64); int r=e72a_decode(d,b,t.samples[i].size,pcm,&rate); if(r>0){ tot+=r; if(out)fwrite(pcm,4,r,out);} else n++; }
    printf("audio rate=%d samples=%ld bad=%d ms=%d cpu=%.2f\n",rate,tot,n,(int)Mp4EndMs(t),now()-t0); e72a_close(d); }
  return 0; }
