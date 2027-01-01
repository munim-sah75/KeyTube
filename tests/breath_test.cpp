// While a long answer is read, how long is the longest time without a chance to show the next picture?
#include "ytv.h"
#include "json.h"
#include <stdio.h>
#include <time.h>
static double Now(){ timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e3+t.tv_nsec/1e6; }
static double last,worst; static int n; static void B(){ double t=Now(); if(t-last>worst) worst=t-last; last=t; n++; }
int main(int c,char** v){ int bad=0; for(int i=1;i<c;i++){ yt::Str s; FILE* f=fopen(v[i],"rb"); char b[4096]; size_t k; while((k=fread(b,1,4096,f))>0) s+=yt::Str(b,k); fclose(f);
  for(int w=0;w<2;w++){ yt::gBreath=B; worst=0; n=0; double t0=last=Now(); { if(w){ yt::VWatch x; yt::ScanVWatch(s,x);} else { yt::VFeed x; yt::ScanVFeed(s,x);} } double e=Now(); if(e-last>worst) worst=e-last; yt::gBreath=0;
    bool ok=worst<0.06*(e-t0)||worst<2; printf("%-22s %s %6d KB: %6.1f ms, %4d chances, longest wait %5.1f ms (%.1f%%) %s\n",strrchr(v[i],'/')+1,w?"details":"list   ",(int)s.size()/1024,e-t0,n,worst,100*worst/(e-t0),ok?"ok":"FAILED"); bad+=!ok; } }
  puts(bad?"=> FAILED":"=> ALL PASS"); return bad; }
