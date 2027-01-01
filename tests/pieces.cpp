// Same steps as the phone's player: head, index, then every piece on its own. Writes a sample dump for image_test.
#include "mp4.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
using namespace yt;
struct M : Mp4Source { const unsigned char* p; size_t n; M(const unsigned char* a,size_t b):p(a),n(b){} U64 Size(){return n;} bool ReadAt(U64 o,void* b,size_t l){ if(o+l>n) return false; memcpy(b,p+o,l); return true; } };
int main(int,char** v){ FILE* f=fopen(v[1],"rb"); fseek(f,0,2); size_t n=ftell(f); rewind(f); unsigned char* d=(unsigned char*)malloc(n); fread(d,1,n,f); fclose(f);
  Str err; M h(d,n<24576?n:24576); Mp4Index ix; if(!Mp4ReadIndex(h,ix,err)){ printf("index: %s\n",err.c_str()); return 1; }
  size_t hl=(size_t)ix.headEnd; Str head((const char*)d,hl); M hs((const unsigned char*)head.data(),hl); Mp4Track t; Mp4ReadFragmented(hs,t,err); printf("head %d, %d pieces, %d ms, codec data %d bytes, timescale %u, '%s'\n",(int)hl,(int)ix.refs.size(),(int)ix.TotalMs(),(int)t.stsd.size(),t.timescale,err.c_str());
  size_t p=t.stsd.find("avcC"), k=0; bool vid=p!=Str::npos; const unsigned char* q=(const unsigned char*)t.stsd.data(); size_t at;
  if(vid){ k=((q[p-4]<<24)|(q[p-3]<<16)|(q[p-2]<<8)|q[p-1])-8; at=p+4; } else { p=t.stsd.find("esds")+8; while(q[p]!=5)p++; p++; while(q[p]&0x80)p++; k=q[p]; at=p+1; }
  FILE* o=fopen(v[2],"wb"); unsigned kk=k; fwrite(&kk,4,1,o); fwrite(q+at,1,k,o); int tot=0,last=-1,back=0;
  for(size_t i=0;i<ix.refs.size();i++){ const Mp4IndexRef& r=ix.refs[i]; unsigned char* b=(unsigned char*)malloc(hl+r.size); memcpy(b,head.data(),hl); memcpy(b+hl,d+r.offset,r.size); M s(b,hl+r.size); Mp4Track ft; if(!Mp4ReadFragmented(s,ft,err,r.offset-hl)){ printf("piece %d: %s\n",(int)i,err.c_str()); return 1; }
    int st=(int)(r.time*1000/ix.timescale); if(i<3||i+1==ix.refs.size()) printf(" piece %d: starts %d ms, %d samples, first sample %d ms (dts %d), sync %d\n",(int)i,st,(int)ft.samples.size(),(int)Mp4SampleMs(ft,0),(int)(ft.samples[0].dts*1000/ft.timescale),ft.samples[0].sync);
    for(size_t j=0;j<ft.samples.size();j++){ unsigned sz=ft.samples[j].size, ms=(unsigned)Mp4SampleMs(ft,j); fwrite(&sz,4,1,o); fwrite(&ms,4,1,o); fwrite(b+ft.samples[j].pos,1,sz,o); tot++; } free(b); }
  fclose(o); (void)last; (void)back; printf("%d samples in all\n",tot); return 0; }
