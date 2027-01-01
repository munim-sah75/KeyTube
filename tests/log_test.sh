#!/bin/bash
# The real LogTrim of sym/log.h on the PC, with strict descriptors
cd "$(dirname "$0")/.."; B=build/logt; rm -rf $B; mkdir -p $B/C:
(cat <<'C'
#include "symnet.h"
__thread Thr* gMe; Thr* gUi; int gPanics,gThreads,gLookups,gPort,gDnsFail,gConnects; std::vector<Iap> gIaps; std::vector<int> gActive,gStarted; int RunOp(Op*){return 0;}
struct TEntry{int iSize;}; struct HBufC8{ int n; TUint8* p; static HBufC8* New(int k){HBufC8* h=new HBufC8;h->n=k;h->p=(TUint8*)malloc(k);return h;} ~HBufC8(){free(p);} };
struct P8:TPtr8{ P8(TUint8* a,int m):TPtr8(a,m){} int Locate(char c){for(int i=0;i<iLen;i++)if(p[i]==c)return i;return -1;} TPtrC8 Mid(int k){ if(k>iLen) Panic("USER",10); return TPtrC8(p+k,iLen-k);} };
struct F2:RFile{ using RFile::Read; int Read(int pos,TDes8& d){fseek(f,pos,0);return RFile::Read(d);} }; struct R2:RFs{ int Entry(const TDesC8& d,TEntry& e){struct stat s; if(stat(Real(d).c_str(),&s))return -1; e.iSize=s.st_size;return 0;} };
static TBuf<32> YtLogPath(RFs&){ return TBuf<32>(_L("C:/log.txt")); }
C
sed -n '/^static inline void LogTrim/,/^}/p' sym/log.h | sed 's/RFs fs/R2 fs/;s/RFile f;/F2 f;/;s/TPtr8 p = h->Des()/P8 p(h->p,h->n)/'
cat <<'C'
int main(){ gUi=Me(); std::string p=std::string(getenv("ROOT"))+"/C:/log.txt"; struct stat s; int bad=0;
 for(int k=0;k<2;k++){ FILE* f=fopen(p.c_str(),"w"); int n=k?6000:1000; for(int i=0;i<n;i++) fprintf(f,"%08d a line of the log, about as long as the usual ones are, so that it is like the real file 12\r\n",i); fclose(f); stat(p.c_str(),&s); long was=s.st_size; LogTrim(); stat(p.c_str(),&s);
  f=fopen(p.c_str(),"r"); char a[200],b[200],l[200]; fgets(a,200,f); fgets(b,200,f); strcpy(l,b); while(fgets(l,200,f)); fclose(f); bool ok=k? (s.st_size<=197000&&s.st_size>190000&&a[0]=='('&&b[8]==' '&&atoi(l)==5999&&strlen(b)==strlen(l)) : s.st_size==was; printf("%ld -> %ld bytes: %s\n",was,(long)s.st_size,ok?"ok":"FAILED"); bad+=!ok; }
 printf(bad||gPanics?"=> FAILED\n":"=> ALL PASS\n"); return bad; }
C
) > $B/t.cpp
g++ -g -w -fpermissive -fsanitize=address,undefined -fno-sanitize=alignment -Itests/shim3 $B/t.cpp -lpthread -o $B/t && ROOT=$B ASAN_OPTIONS=detect_leaks=0 $B/t
