// Just enough Symbian to run sym/unlock.cpp on a PC (tests only). Paths become files below $ROOT.
#pragma once
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <string>
typedef int TInt; typedef unsigned char TUint8; typedef unsigned TUint32; typedef int TBool; typedef void TAny; typedef unsigned short TText;
#define ETrue 1
#define EFalse 0
#define _L8(x) TPtrC8((const TUint8*)x, strlen(x))
#define _L(x) TPtrC8((const TUint8*)x, strlen(x))
enum { KErrNone=0,KErrNotFound=-1,KErrGeneral=-2,KErrNoMemory=-4,KErrEof=-25 }; const int KRequestPending=1; enum TLeave{ELeave};
struct TChar { char c; TChar(int a):c(a){} };
struct TPtrC8; struct TDesC8 { const TUint8* p; int n; TDesC8(const TUint8* a=0,int b=0):p(a),n(b){} const TUint8* Ptr() const{return p;} int Length() const{return n;} int Locate(char c) const{ for(int i=0;i<n;i++) if(p[i]==c) return i; return -1; } bool operator==(const TDesC8& o) const{return n==o.n&&!memcmp(p,o.p,n);} bool operator!=(const TDesC8& o) const{return !(*this==o);} inline TPtrC8 Left(int k) const; inline TPtrC8 Right(int k) const; std::string s() const{return std::string((const char*)p,n);} };
struct TPtrC8 : TDesC8 { TPtrC8():TDesC8(){} TPtrC8(const TUint8* a,int b):TDesC8(a,b){} TPtrC8(const TUint8* a):TDesC8(a,strlen((const char*)a)){} void Set(const TDesC8& d){p=d.p;n=d.n;} };
TPtrC8 TDesC8::Left(int k) const{return TPtrC8(p,k<n?k:n);} TPtrC8 TDesC8::Right(int k) const{return k<n?TPtrC8(p+n-k,k):TPtrC8(p,n);}
typedef TDesC8 TDesC;
struct TDes8 : TDesC8 { void SetLength(int k){ n=k; } TUint8* w; int max; TDes8(TUint8* a,int m):TDesC8(a,0),w(a),max(m){} void need(int k){ if(k>max){ printf("DESCRIPTOR OVERFLOW %d > %d\n",k,max); abort(); } } void Zero(){n=0;} void Copy(const TDesC8& d){ need(d.n); memmove(w,d.p,d.n); n=d.n; } void Append(const TDesC8& d){ need(n+d.n); memmove(w+n,d.p,d.n); n+=d.n; } void Append(TChar c){ need(n+1); w[n++]=c.c; } void Append(char c){Append(TChar(c));} void AppendNum(int v){ char b[20]; sprintf(b,"%d",v); Append(_L8(b)); } void Num(int v){Zero();AppendNum(v);}
  void AppendFormat(const TDesC8 f,...){ char b[2000]; va_list a; va_start(a,f); vsnprintf(b,sizeof b,f.s().c_str(),a); va_end(a); Append(_L8(b)); } void Format(const TDesC8 f,...){ char b[2000]; va_list a; va_start(a,f); vsnprintf(b,sizeof b,f.s().c_str(),a); va_end(a); Zero(); Append(_L8(b)); } };
typedef TDes8 TDes;
struct TPtr8 : TDes8 { TPtr8(TUint8* a,int m):TDes8(a,m){} };
template<int N> struct TBuf8 : TDes8 { TUint8 b[N]; TBuf8():TDes8(b,N){} explicit TBuf8(const TDesC8& d):TDes8(b,N){Copy(d);} TBuf8(const TBuf8& d):TDes8(b,N){Copy(d);} TBuf8& operator=(const TBuf8& d){Copy(d);return *this;} };
template<int N> struct TBuf : TBuf8<N> { TBuf(){} explicit TBuf(const TDesC8& d):TBuf8<N>(d){} }; typedef TBuf<256> TFileName;
struct CBase { static void* operator new(size_t n){return calloc(1,n);} static void* operator new(size_t n,TLeave){return calloc(1,n);} static void operator delete(void* p){free(p);} virtual ~CBase(){} };
#define TRAPD(e,x) TInt e=KErrNone; x
struct CTrapCleanup { static CTrapCleanup* New(){return new CTrapCleanup;} };
extern int gAllocLeft; extern __thread bool gInThread; struct ExitNow { int why; };
struct TExitCategoryName : TBuf<32> {};
enum { EExitKill,EExitTerminate,EExitPanic,EExitPending }; enum { EPriorityLess };
struct TRequestStatus { int v; TRequestStatus& operator=(int a){v=a;return *this;} };
typedef TInt(*TThreadFunction)(TAny*);
struct RThread { pthread_t t; TThreadFunction f; TAny* p; volatile int type,why; bool joined; RThread():type(EExitPending){} int st; TInt Create(const TDesC8&,TThreadFunction a,int s,int,int,TAny* b){ if(s>0x14000) return -40; st=s; f=a;p=b;type=EExitPending;why=0;joined=false;return 0;} static void* go(void* x){ RThread* r=(RThread*)x; gInThread=true; try { r->why=r->f(r->p); r->type=EExitKill; } catch(ExitNow& e){ r->why=e.why; r->type=EExitKill; } return 0; } void Resume(){ pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a,getenv("BIGSTACK")?2<<20:st+8192); pthread_create(&t,&a,go,this);} void SetPriority(int){} void Logon(TRequestStatus&){} void Kill(int){} int ExitType(){return type;} int ExitReason(){return why;} TExitCategoryName ExitCategory(){return TExitCategoryName();} void Close(){ if(!joined) pthread_join(t,0); joined=true; } };
struct User { static void* Alloc(int n){ if(gInThread&&gAllocLeft>=0){ if(gAllocLeft<n) return 0; gAllocLeft-=n; } return malloc(n);} static void Free(void* p){free(p);} static TUint32 NTickCount(){ timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1000+t.tv_nsec/1000000; } static void Exit(int w){ ExitNow e; e.why=w; throw e; } static void WaitForRequest(TRequestStatus&){} };
struct TTimeIntervalSeconds { int v; int Int(){return v;} }; enum { EJanuary }; struct TDateTime { TDateTime(int,int,int,int,int,int,int){} }; struct TTime { TTime(){} TTime(const TDateTime&){} void UniversalTime(){} int SecondsFrom(const TTime&,TTimeIntervalSeconds& s){s.v=time(0);return 0;} };
struct HALData { enum { EMemoryRAMFree }; }; struct HAL { static int Get(int,int& v){v=45<<20;return 0;} };
// files
inline std::string real(const TDesC8& d){ std::string s=d.s(); for(size_t i=0;i<s.size();i++) if(s[i]=='\\') s[i]='/'; return std::string(getenv("ROOT"))+"/"+s; }
struct TEntry { int iSize; }; enum { EFileRead=0,EFileShareAny=1,EFileWrite=2 }; extern int gDiskLeft;
struct RFs { int Replace(const TDesC8& a,const TDesC8& b){ return rename(real(a).c_str(),real(b).c_str()); } int Connect(){return 0;} void Close(){} int MkDirAll(const TDesC8& d){ std::string p=real(d); for(size_t i=1;i<p.size();i++) if(p[i]=='/') mkdir(p.substr(0,i).c_str(),0777); return 0; } int Entry(const TDesC8& d,TEntry& e){ struct stat s; if(stat(real(d).c_str(),&s)) return KErrNotFound; e.iSize=s.st_size; return 0; } int Delete(const TDesC8& d){ return unlink(real(d).c_str())?KErrNotFound:0; } int Rename(const TDesC8& a,const TDesC8& b){ if(!access(real(b).c_str(),F_OK)) return -11; return rename(real(a).c_str(),real(b).c_str())?-1:0; } };
struct RFile { FILE* f; int Flush(){return fflush(f);} int Open(RFs&,const TDesC8& d,int){ f=fopen(real(d).c_str(),"rb"); return f?0:KErrNotFound; } int Replace(RFs&,const TDesC8& d,int){ f=fopen(real(d).c_str(),"wb"); return f?0:-1; } int Size(int& n){ fseek(f,0,2); n=ftell(f); rewind(f); return 0; } int Read(TDes8& d){ d.n=fread(d.w,1,d.max,f); return 0; } int Write(const TDesC8& d){ if(gDiskLeft>=0){ if(gDiskLeft<d.n) return -26; gDiskLeft-=d.n; } return (int)fwrite(d.p,1,d.n,f)==d.n?0:-26; } void Close(){fclose(f);} };
struct CFileMan { static CFileMan* NewL(RFs&){return new CFileMan;} int Delete(const TDesC8& d){ std::string p=real(d); p=p.substr(0,p.rfind('/')); DIR* q=opendir(p.c_str()); if(!q) return -1; while(dirent* e=readdir(q)) if(e->d_name[0]!='.') unlink((p+"/"+e->d_name).c_str()); closedir(q); return 0; } };
