// Just enough of the Symbian API to run sym/kplayer.cpp on Linux (tests only).
#pragma once
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>
#include <new>
#include <vector>
#include <deque>
typedef int TInt; typedef unsigned TUint; typedef unsigned char TUint8; typedef short TInt16; typedef unsigned short TUint16; typedef unsigned TUint32; typedef int TBool; typedef long long TInt64; typedef void TAny;
#define ETrue 1
#define EFalse 0
#define IMPORT_C
enum { KErrNone=0, KErrNotFound=-1, KErrGeneral=-2, KErrCancel=-3, KErrNoMemory=-4, KErrNotSupported=-5, KErrUnderflow=-10, KErrCorrupt=-20, KErrAbort=-39 };
struct TDesC8 { const TUint8* p; int n; TDesC8(const TUint8* a=0,int b=0):p(a),n(b){} const TUint8* Ptr() const {return p;} int Length() const {return n;} };
struct TPtrC8 : TDesC8 { TPtrC8(const TUint8* a=0,int b=0):TDesC8(a,b){} void Set(const TUint8* a,int b){p=a;n=b;} };
template<int N> struct TBuf8 { char b[N+8]; void Format(const char* f,...){ va_list a; va_start(a,f); vsnprintf(b,N,f,a); va_end(a);} const TUint8* Ptr() const {return (const TUint8*)b;} int Length() const {return strlen(b);} template<class T> void Copy(const T&){b[0]=0;} };
template<int N> struct TBuf : TBuf8<N> {};
#define _L8(x) x
#define _L(x) x
enum TLeave { ELeave };
struct CBase { static void* operator new(size_t n,TLeave){ return calloc(1,n);} virtual ~CBase(){} static void* operator new(size_t n){ return calloc(1,n);} static void operator delete(void* p){free(p);} };
inline void* operator new(size_t n, TLeave){ return calloc(1,n); }
struct CleanupStack { static void PushL(void*){} static void Pop(){} };
#define TRAPD(e,x) TInt e=KErrNone; x
struct CTrapCleanup { static CTrapCleanup* New(){ return new CTrapCleanup; } };
struct TRequestStatus {};
struct RCriticalSection { pthread_mutex_t* m; TInt CreateLocal(){ m=new pthread_mutex_t; pthread_mutex_init(m,0); return 0;} void Wait(){pthread_mutex_lock(m);} void Signal(){pthread_mutex_unlock(m);} void Close(){} };
template<class T> struct RPointerArray { std::vector<T*>* v; std::vector<T*>& V(){ if(!v) v=new std::vector<T*>; return *v; } TInt Count(){return V().size();} T*& operator[](int i){return V().at(i);} TInt Append(T* t){V().push_back(t);return 0;} void Remove(int i){V().erase(V().begin()+i);} void Reset(){V().clear();} void Close(){} };
struct User { static void* Alloc(TInt n){return malloc(n);} static void Free(void* p){free(p);} static TUint32 NTickCount(){ timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (TUint32)(t.tv_sec*1000LL+t.tv_nsec/1000000+0xfffe0000u); } static void After(int us){usleep(us);} static void AfterHighRes(int us){usleep(us);} static void LeaveIfError(int e){ if(e<0) abort(); } static void WaitForRequest(TRequestStatus&){} };
struct Mem { static void Copy(void* a,const void* b,int n){memcpy(a,b,n);} static void FillZ(void* a,int n){memset(a,0,n);} };
struct HALData { enum { EMemoryRAMFree }; }; struct HAL { static int Get(int,int& v){ v=40<<20; return 0; } };
template<class T> T Min(T a,T b){return a<b?a:b;}
template<class T> T Max(T a,T b){return a>b?a:b;}
typedef double TReal;
struct TCallBack { TInt(*f)(TAny*); TAny* p; TCallBack(TInt(*a)(TAny*),TAny* b):f(a),p(b){} };
enum TThreadPriority { EPriorityLess, EPriorityNormal, EPriorityMore }; enum { EExitPanic=2 };
struct TExitCategoryName {};
typedef TInt(*TThreadFunction)(TAny*);
struct RThread { pthread_t t; TThreadFunction f; TAny* p; bool up; int st; template<class N> TInt Create(const N&,TThreadFunction a,int s,void*,TAny* b){ if(s>0x14000) return -40; st=s; f=a;p=b;up=false;return 0;} void SetPriority(int){} static void* go(void* x){ RThread* r=(RThread*)x; r->f(r->p); return 0; } void Resume(){up=true; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at,st+8192); pthread_create(&t,&at,go,this);} void Logon(TRequestStatus&){ if(up) pthread_join(t,0); up=false; } void Kill(int){} void Close(){} int ExitType(){return 0;} int ExitReason(){return 0;} TExitCategoryName ExitCategory(){return TExitCategoryName();} };
struct TTimeIntervalMicroSeconds { TInt64 v; TInt64 Int64() const {return v;} };
struct Runner { virtual ~Runner(){} virtual void Step()=0; };
struct CActive { enum { EPriorityStandard }; };
struct CActiveScheduler { std::vector<Runner*> r; bool stop; static CActiveScheduler*& Cur(){ static __thread CActiveScheduler* c; return c; } CActiveScheduler():stop(false){} static void Install(CActiveScheduler* s){Cur()=s;} static CActiveScheduler* Current(){return Cur();} static void Stop(){Cur()->stop=true;} static void Start(){ CActiveScheduler* s=Cur(); while(!s->stop){ for(size_t i=0;i<s->r.size();i++) s->r[i]->Step(); usleep(2000);} } static void Add(Runner* x){Cur()->r.push_back(x);} static void Drop(Runner* x){ std::vector<Runner*>& v=Cur()->r; for(size_t i=0;i<v.size();i++) if(v[i]==x) v.erase(v.begin()+i--); } };
struct CPeriodic : Runner { TCallBack c; TUint32 next; int iv; CPeriodic():c(0,0){} static CPeriodic* NewL(int){return new CPeriodic;} void Start(int,int us,TCallBack a){c=a;iv=us/1000;next=User::NTickCount()+iv;CActiveScheduler::Add(this);} void Step(){ if((int)(User::NTickCount()-next)>=0){next+=iv;c.f(c.p);} } ~CPeriodic(){CActiveScheduler::Drop(this);} };
struct TMdaAudioDataSettings { enum { ESampleRate22050Hz=22050,ESampleRate24000Hz=24000,ESampleRate32000Hz=32000,ESampleRate44100Hz=44100,ESampleRate48000Hz=48000,EChannelsStereo=2,ENoNetworkRouting=1 }; int iSampleRate,iChannels,iFlags,iVolume; void Query(){} };
enum { EMdaPriorityPreferenceTimeAndQuality };
struct MMdaAudioOutputStreamCallback { virtual void MaoscOpenComplete(TInt)=0; virtual void MaoscBufferCopied(TInt,const TDesC8&)=0; virtual void MaoscPlayComplete(TInt)=0; };
// Plays in real time; hands a buffer back when less than 120 ms is left in the "device".
extern volatile int gUnderruns;
struct CMdaAudioOutputStream : Runner { MMdaAudioOutputStreamCallback* cb; int rate; bool opened,dry; std::deque<const TDesC8*> q; long long in,start; bool run; double base;
  CMdaAudioOutputStream():rate(44100),opened(false),dry(false),in(0),run(false),base(0){}
  static CMdaAudioOutputStream* NewL(MMdaAudioOutputStreamCallback& c,int,int){ CMdaAudioOutputStream* o=new CMdaAudioOutputStream; o->cb=&c; CActiveScheduler::Add(o); return o; } ~CMdaAudioOutputStream(){CActiveScheduler::Drop(this);}
  void Open(TMdaAudioDataSettings* s){rate=s->iSampleRate;} void SetAudioPropertiesL(int r,int){rate=r;} void SetPriority(int,int){} void SetVolume(int){} int MaxVolume(){return 10;} void Stop(){run=false;}
  static long long us(){ timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1000000LL+t.tv_nsec/1000; }
  long long played(){ if(!run) return (long long)base; long long p=(long long)base+(us()-start)*rate/1000000; return p<in?p:in; }
  void WriteL(const TDesC8& d){ q.push_back(&d); }
  TTimeIntervalMicroSeconds Position(){ TTimeIntervalMicroSeconds t; t.v=played()*1000000/rate; return t; }
  void Step(){ if(!opened){opened=true;cb->MaoscOpenComplete(0);return;} long long p=played(); if(run&&p>=in&&in){ gUnderruns++; base=in; run=false; cb->MaoscPlayComplete(KErrUnderflow);} 
    if(q.size()&&in-p<rate*12/100){ const TDesC8* d=q.front(); q.pop_front(); in+=d->Length()/4; if(!run){run=true;start=us();base=p;} cb->MaoscBufferCopied(0,*d);} } };
enum TDisplayMode { EColor64K, EColor16MU };
struct TSize { int iWidth,iHeight; TSize(int a=0,int b=0):iWidth(a),iHeight(b){} bool operator!=(const TSize& o)const{return iWidth!=o.iWidth||iHeight!=o.iHeight;} };
struct CFbsBitmap { void* b; CFbsBitmap():b(0){} void Reset(){free(b);b=0;} int Create(TSize s,int m){b=malloc(s.iWidth*s.iHeight*(m?4:2));return 0;} static int ScanLineLength(int w,int m){return w*(m?4:2);} void LockHeap(){} void UnlockHeap(){} void* DataAddress(){return b;} };
