// Just enough of Symbian to run the REAL sym/net.cpp on a PC (tests only): threads with panics, request statuses,
// sockets, name lookup. Descriptors keep their length and their maximum length inside the object, as on the phone:
// one that was cleared with zeros has room for 0 bytes, and writing to it ends the thread.
#pragma once
#include <pthread.h>
#include <semaphore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <time.h>
#include <unistd.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <malloc.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <string>
#include <vector>
#include <atomic>
#include <new>
#undef s6_addr
typedef int TInt; typedef unsigned TUint; typedef unsigned char TUint8; typedef unsigned short TUint16; typedef unsigned TUint32; typedef int TBool; typedef long long TInt64; typedef void TAny; typedef unsigned char TText;
#define ETrue 1
#define EFalse 0
#define IMPORT_C
#define _LIT(n,s) static const TPtrC8 n((const TUint8*)s, sizeof(s)-1)
#define _L(s) TPtrC8((const TUint8*)s, sizeof(s)-1)
#define _L8(s) TPtrC8((const TUint8*)s, sizeof(s)-1)
#define VA_LIST va_list
enum { KErrNone=0,KErrNotFound=-1,KErrGeneral=-2,KErrCancel=-3,KErrNoMemory=-4,KErrNotSupported=-5,KErrArgument=-6,KErrOverflow=-9,KErrDied=-13,KErrInUse=-14,KErrNotReady=-18,KErrCorrupt=-20,KErrEof=-25,KErrTimedOut=-33,KErrCouldNotConnect=-34,KErrDisconnected=-36,KErrTooBig=-40 };
const TInt KRequestPending = (TInt)0x80000001;
// ---- threads and panics
struct Thr { sem_t sem; pthread_t t; int type, reason; const char* cat; volatile bool done; std::vector<struct TRequestStatus*> logon; int id; };
extern __thread Thr* gMe; extern int gPanics;
struct Dead {}; inline void Panic(const char* c, int r) { gPanics++; fprintf(stderr, "    PANIC %s %d in thread %d\n", c, r, gMe ? gMe->id : -1); if (gMe && gMe->id) { gMe->type = 2; gMe->cat = c; gMe->reason = r; throw Dead(); } abort(); }
struct TRequestStatus { std::atomic<int> v; TRequestStatus():v(0){} TInt operator=(TInt a){ v=a; return a; } bool operator==(TInt a) const { return v==a; } bool operator!=(TInt a) const { return v!=a; } TInt Int() const { return v; } };
inline Thr* Me() { if (!gMe) { gMe = new Thr; sem_init(&gMe->sem,0,0); gMe->id = 0; gMe->done = false; } return gMe; }
inline void Complete(Thr* t, TRequestStatus* s, int e) { s->v = e; sem_post(&t->sem); }
// ---- descriptors (kind 0 = the bytes follow inside the object, so a zeroed one is an empty buffer without room)
struct TPtrC8;
struct TDesC8 { TInt iLen, kind; TDesC8(int n,int k):iLen(n),kind(k){} const TUint8* Ptr() const; TInt Length() const { return iLen; } bool operator==(const TDesC8& o) const { return iLen==o.iLen && !memcmp(Ptr(),o.Ptr(),iLen); } TInt Find(const TDesC8& o) const { size_t r=S().find(o.S()); return r==std::string::npos?KErrNotFound:(TInt)r; } inline TPtrC8 Left(int n) const; std::string S() const { return std::string((const char*)Ptr(), iLen); } };
struct TDes8 : TDesC8 { TInt iMax; TDes8(int n,int m,int k):TDesC8(n,k),iMax(m){} TUint8* W() const { return (TUint8*)Ptr(); }
  void Need(int n) const { if (n > iMax || n < 0) Panic("USER", 11); } TInt MaxLength() const { return iMax; } void Zero(){iLen=0;} void SetLength(int n){Need(n);iLen=n;} void FillZ(){memset(W(),0,iLen);}
  void Copy(const TDesC8& d){ Need(d.iLen); memmove(W(),d.Ptr(),d.iLen); iLen=d.iLen; } void Append(const TDesC8& d){ Need(iLen+d.iLen); memcpy(W()+iLen,d.Ptr(),d.iLen); iLen+=d.iLen; } void Append(char c){ Need(iLen+1); W()[iLen++]=c; }
  void AppendNum(int v){ char b[16]; int n=sprintf(b,"%d",v); Need(iLen+n); memcpy(W()+iLen,b,n); iLen+=n; } void LowerCase(){} void Put(const char* f,va_list a){ char b[4000]; int n=vsnprintf(b,sizeof b,f,a); Need(n); memcpy(W(),b,n); iLen=n; } inline void Format(TPtrC8 f,...); };
struct TPtrC8 : TDesC8 { const TUint8* p; TPtrC8():TDesC8(0,1),p(0){} TPtrC8(const TUint8* a,int n):TDesC8(n,1),p(a){} explicit TPtrC8(const TUint8* a):TDesC8(strlen((const char*)a),1),p(a){} TPtrC8(const TDesC8& d):TDesC8(d.iLen,1),p(d.Ptr()){} explicit TPtrC8(const char* a):TDesC8(strlen(a),1),p((const TUint8*)a){} };
struct TPtr8 : TDes8 { TUint8* p; TPtr8(TUint8* a,int m):TDes8(0,m,2),p(a){} TPtr8(TUint8* a,int n,int m):TDes8(n,m,2),p(a){} };
template<int N> struct TBuf8 : TDes8 { TUint8 b[N]; TBuf8():TDes8(0,N,0){} TBuf8(const TBuf8& o):TDes8(0,N,0){Copy(o);} explicit TBuf8(const TDesC8& o):TDes8(0,N,0){Copy(o);} TBuf8& operator=(const TBuf8& o){Copy(o);return *this;} };
inline const TUint8* TDesC8::Ptr() const { return kind==1 ? ((TPtrC8*)this)->p : kind==2 ? ((TPtr8*)this)->p : (const TUint8*)((TBuf8<1>*)this)->b; }
inline TPtrC8 TDesC8::Left(int n) const { return TPtrC8(Ptr(), n<iLen?n:iLen); }
inline void TDes8::Format(TPtrC8 f,...) { std::string z=f.S(); va_list a; va_start(a,f); Put(z.c_str(),a); va_end(a); }
typedef TDesC8 TDesC; typedef TDes8 TDes; typedef TPtrC8 TPtrC;
template<int N> struct TBuf : TBuf8<N> { TBuf(){} explicit TBuf(const TDesC8& d):TBuf8<N>(d){} TBuf& operator=(const TDesC8& d){this->Copy(d);return *this;} };
#define KNullDesC8 TPtrC8()
typedef TBuf<256> TFileName; typedef TBuf<16> TExitCategoryName;
struct TLex8 { std::string s; TLex8(const TDesC8& d):s(d.S()){} int Val(int& v){ if(s.empty()||s[0]<'0'||s[0]>'9') return KErrGeneral; v=atoi(s.c_str()); return 0; } };
// ---- memory, threads, time
struct Mem { static void Copy(void* a,const void* b,int n){memcpy(a,b,n);} static void FillZ(void* a,int n){memset(a,0,n);} };
enum TLeave { ELeave }; struct Leave { int e; };
inline void* operator new(size_t n,TLeave){ return calloc(1,n); }
struct CBase { static void* operator new(size_t n){return calloc(1,n);} static void* operator new(size_t n,TLeave){return calloc(1,n);} static void* operator new(size_t,void* p){return p;} static void operator delete(void* p){free(p);} virtual ~CBase(){} };
struct Err_ { static void Set(int& a,const Leave& l){ a=l.e; } };
#define TRAPD(er,x) TInt er=0; try { x; } catch(Leave& l_){ Err_::Set(er,l_); }
#define TRAP_IGNORE(x) try { x; } catch(Leave&){}
struct CleanupStack { static void PushL(void*){} static void Pop(void*){} static void PopAndDestroy(void*){} };
struct CTrapCleanup { static CTrapCleanup* New(){ return new CTrapCleanup; } };
inline TUint32 Ms(){ timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return (TUint32)(t.tv_sec*1000LL+t.tv_nsec/1000000); }
struct User { static void* Alloc(int n){return malloc(n);} static void* AllocL(int n){return malloc(n);} static void* AllocZ(int n){return calloc(1,n);} static void* ReAlloc(void* p,int n){return realloc(p,n);} static void Free(void* p){free(p);} static int Available(int& b){b=1<<20;return b;}
  static TUint32 NTickCount(){return Ms();} static TUint32 TickCount(){return Ms()/16;} static TUint32 FastCounter(){timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_nsec;} static void After(int us){usleep(us);} static void AfterHighRes(int us){usleep(us);} static void LeaveIfError(int e){if(e<0){Leave l;l.e=e;throw l;}}
  static void WaitForRequest(TRequestStatus& s){ int extra=0; Thr* m=Me(); do { sem_wait(&m->sem); if(s==KRequestPending) extra++; else break; } while(1); while(extra--) sem_post(&m->sem); }
  static void WaitForRequest(TRequestStatus& a,TRequestStatus& b){ int extra=0; Thr* m=Me(); do { sem_wait(&m->sem); if(a==KRequestPending&&b==KRequestPending) extra++; else break; } while(1); while(extra--) sem_post(&m->sem); }
  static void RequestComplete(TRequestStatus*& s,int e){ TRequestStatus* q=s; s=0; Complete(Me(),q,e); } };
struct Math { static TUint32 Random(){ return (TUint32)rand()*2654435761u; } };
struct RCriticalSection { pthread_mutex_t* m; int CreateLocal(){m=new pthread_mutex_t;pthread_mutex_init(m,0);return 0;} void Wait(){pthread_mutex_lock(m);} void Signal(){pthread_mutex_unlock(m);} void Close(){} };
struct RSemaphore { sem_t* s; int CreateLocal(int n){s=new sem_t;sem_init(s,0,n);return 0;} void Wait(){sem_wait(s);} void Signal(){sem_post(s);} void Close(){} };
typedef TInt(*TThreadFunction)(TAny*); enum { EOwnerProcess, EPriorityLess, EExitKill=0, EExitTerminate, EExitPanic, EExitPending }; typedef int TExitType;
struct Go { TThreadFunction f; TAny* p; Thr* t; }; inline void Ended(Thr* t){ t->done=true; std::vector<TRequestStatus*> l; l.swap(t->logon); extern Thr* gUi; for(size_t i=0;i<l.size();i++) Complete(gUi,l[i],t->reason); }
inline void* GoMain(void* x){ Go g=*(Go*)x; gMe=g.t; int r=0; try { r=g.f(g.p); g.t->type=EExitKill; g.t->reason=r; } catch(Dead&){} Ended(g.t); return 0; }
extern int gThreads;
struct RThread { Thr* t; Go g; int st; RThread():t(0){} int Id(){return Me()->id;} int Open(int){ t=Me(); return 0; } int Create(const TDesC8&,TThreadFunction f,int s,int,int,TAny* p,int){ t=new Thr; sem_init(&t->sem,0,0); t->type=EExitPending; t->reason=0; t->cat=""; t->done=false; t->id=++gThreads; g.f=f;g.p=p;g.t=t; st=s; return 0; } void SetPriority(int){} void Resume(){ pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a,256<<10); pthread_create(&t->t,&a,GoMain,new Go(g)); }
  void RequestComplete(TRequestStatus*& s,int e){ TRequestStatus* q=s; Complete(t,q,e); } void Logon(TRequestStatus& s){ s=KRequestPending; if(t->done) Complete(Me(),&s,t->reason); else t->logon.push_back(&s); } void LogonCancel(TRequestStatus& s){ if(s==KRequestPending){ t->logon.clear(); Complete(Me(),&s,KErrCancel); } } int ExitType(){return t->type;} int ExitReason(){return t->reason;} TExitCategoryName ExitCategory(){return TExitCategoryName(TPtrC8(t->cat));} void Kill(int){ fprintf(stderr,"KILL\n"); abort(); } void Close(){} };
struct RProcess { int Id(){return 1;} };
struct TTimeMs { TInt64 v; struct R { TInt64 q; TInt64 Int64(){return q;} }; }; enum TMonth { EJanuary };
struct TDateTime { tm t; int Year(){return t.tm_year+1900;} TMonth Month(){return (TMonth)t.tm_mon;} int Day(){return t.tm_mday-1;} int Hour(){return t.tm_hour;} int Minute(){return t.tm_min;} int Second(){return t.tm_sec;} };
struct TTime { TInt64 us; void Now(){timespec t;clock_gettime(CLOCK_REALTIME,&t);us=t.tv_sec*1000000LL+t.tv_nsec/1000;} void HomeTime(){Now();} void UniversalTime(){Now();} TInt64 Int64(){return us;} TDateTime DateTime(){TDateTime d;time_t s=us/1000000;gmtime_r(&s,&d.t);return d;} TTimeMs::R MicroSecondsFrom(const TTime& o){TTimeMs::R r;r.q=us-o.us;return r;} };
struct HALData { enum { EMemoryRAMFree,EMachineUid,ESystemTickPeriod,ECPUSpeed,EPowerBatteryStatus,EDisplayState,ENanoTickPeriod }; }; struct HAL { static int Get(int,int& v){v=1000;return 0;} };
struct RRandomSession { void ConnectL(){} int GetRandom(TDes8& d){for(int i=0;i<d.iLen;i++)d.W()[i]=rand();return 0;} void Close(){} };
// one helper thread per asynchronous call
struct Op { Thr* who; TRequestStatus* s; volatile bool stop; volatile bool* live; int fd,what,us; TUint8* buf; int len; TDes8* out; sockaddr_in to; };
int RunOp(Op* o); inline void* OpMain(void* x){ Op* o=(Op*)x; int e=RunOp(o); TRequestStatus* s=o->s; Thr* w=o->who; o->stop=true; Complete(w,s,e); return 0; }
inline void Start(Op* o,TRequestStatus& s){ s=KRequestPending; o->who=Me(); o->s=&s; o->stop=false; pthread_t t; pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setdetachstate(&a,PTHREAD_CREATE_DETACHED); pthread_attr_setstacksize(&a,64<<10); pthread_create(&t,&a,OpMain,o); }
struct RTimer { Op* o; int CreateLocal(){o=0;return 0;} void After(TRequestStatus& s,int us){ o=new Op; o->what=0;o->us=us; Start(o,s);} void Cancel(){ if(o) o->stop=true; } void Close(){} };
// ---- active objects
struct CActive : CBase { enum { EPriorityStandard }; TRequestStatus iStatus; bool act; CActive(int):act(false){} void SetActive(){ if(act) Panic("E32USER-CBase",42); act=true; } void Cancel(){ if(act){ DoCancel(); User::WaitForRequest(iStatus); act=false; } } virtual void RunL()=0; virtual void DoCancel()=0; };
struct CActiveScheduler { static std::vector<CActive*>& L(){static std::vector<CActive*> v;return v;} static void Add(CActive* a){L().push_back(a);} static void Drop(CActive* a){for(size_t i=0;i<L().size();i++) if(L()[i]==a) L().erase(L().begin()+i--);}
  static bool Step(int ms){ timespec t; clock_gettime(CLOCK_REALTIME,&t); t.tv_nsec+=ms*1000000LL; t.tv_sec+=t.tv_nsec/1000000000; t.tv_nsec%=1000000000; if(sem_timedwait(&Me()->sem,&t)) return false; for(size_t i=0;i<L().size();i++) if(L()[i]->act&&L()[i]->iStatus!=KRequestPending){ L()[i]->act=false; L()[i]->RunL(); return true; } Panic("E32USER-CBase",46); return false; } };
// ---- files below $ROOT
inline std::string Real(const TDesC8& d){ std::string s=d.S(); for(size_t i=0;i<s.size();i++) if(s[i]=='\\') s[i]='/'; return std::string(getenv("ROOT"))+"/"+s; }
enum { EFileRead=0,EFileShareAny=1,EFileWrite=2 }; enum TSeek { ESeekEnd };
struct RFs { int Connect(){return 0;} void Close(){} int MkDirAll(const TDesC8& d){ std::string p=Real(d); for(size_t i=1;i<p.size();i++) if(p[i]=='/') mkdir(p.substr(0,i).c_str(),0777); return 0; } int Delete(const TDesC8& d){return unlink(Real(d).c_str())?KErrNotFound:0;} int Replace(const TDesC8& a,const TDesC8& b){return rename(Real(a).c_str(),Real(b).c_str())?-1:0;} };
struct RFile { FILE* f; int Open(RFs&,const TDesC8& d,int m){f=fopen(Real(d).c_str(),m&2?"r+b":"rb");return f?0:KErrNotFound;} int Replace(RFs&,const TDesC8& d,int){f=fopen(Real(d).c_str(),"wb");return f?0:-1;} int Read(TDes8& d){d.iLen=fread(d.W(),1,d.iMax,f);return 0;} int Write(const TDesC8& d){return (int)fwrite(d.Ptr(),1,d.iLen,f)==d.iLen?0:-26;} int Seek(int,int& p){fseek(f,0,2);p=ftell(f);return 0;} int SetSize(int n){fflush(f);return ftruncate(fileno(f),n);} int Flush(){return fflush(f);} void Close(){fclose(f);} };
// ---- network
enum { KAfInet=0x800, KSockStream=1, KProtocolInetTcp=6, KProtocolInetUdp=17 };
struct TSockAddr : TBuf8<32> { TSockAddr(){} };          // as in es_sock.h: an address IS a descriptor
struct TInetAddr : TSockAddr { TInetAddr(){Set(0,0,0);} TInetAddr(const TSockAddr& a):TSockAddr(a){} void Set(TUint32 f,TUint32 p,TUint32 ip){SetLength(12);memcpy(b,&f,4);memcpy(b+4,&p,4);memcpy(b+8,&ip,4);} TUint32 G(int i) const{TUint32 v;memcpy(&v,b+i,4);return v;} TUint32 Family() const{return G(0);} TUint32 Address() const{return G(8);} void SetAddress(TUint32 a){Set(KAfInet,G(4),a);} void SetPort(TUint p){Set(G(0),p,G(8));} TUint Port() const{return G(4);} int Input(const TDesC8& d){in_addr a; if(!inet_aton(d.S().c_str(),&a)) return KErrArgument; Set(KAfInet,0,ntohl(a.s_addr)); return 0;} };
struct TConnectionInfo { TUint iIapId; }; template<class T> struct TPckgBuf { T t; T& operator()(){return t;} }; struct TNameRecord { TSockAddr iAddr; }; typedef TPckgBuf<TNameRecord> TNameEntry;
// access points: state 0 fine, 1 does not start (out of reach), 2 starts but has no internet
struct Iap { int id; const char* name; const char* bearer; int state; }; extern std::vector<Iap> gIaps; extern std::vector<int> gActive, gStarted; inline int IapState(int id){ for(size_t i=0;i<gIaps.size();i++) if(gIaps[i].id==id) return gIaps[i].state; return 0; }
struct TCommDbConnPref { int id; void SetIapId(int i){id=i;} void SetDialogPreference(int){} }; enum { ECommDbDialogPrefDoNotPrompt };
struct RSocketServ { int Connect(){return 0;} void Close(){} };
struct RConnection { int id; Op* o; int Open(RSocketServ&){id=0;o=0;return 0;} void Close(){} int EnumerateConnections(TUint& n){n=gActive.size();return 0;} int GetConnectionInfo(int k,TPckgBuf<TConnectionInfo>& i){i.t.iIapId=gActive[k-1];return 0;} void Start(TCommDbConnPref& p,TRequestStatus& s){id=p.id;gStarted.push_back(id);o=new Op;o->what=IapState(id)==1?8:0;o->us=20000;::Start(o,s);} };
extern int gLookups, gPort, gDnsFail, gConnects;
struct RHostResolver { Op* o; int id; int Open(RSocketServ&,int,int,RConnection& c){o=0;id=c.id;return 0;} void GetByName(const TDesC8&,TNameEntry& n,TRequestStatus& s){gLookups++;TInetAddr a;a.Set(KAfInet,0,0x7F000001);n().iAddr=a;o=new Op;o->what=0;o->us=5000;::Start(o,s); if(gDnsFail){gDnsFail--;o->what=9;} if(IapState(id)==2) o->what=9;} void Next(TNameEntry&,TRequestStatus& s){o=new Op;o->what=9;::Start(o,s);} void Cancel(){if(o)o->stop=true;} void Close(){} };
typedef int TSockXfrLength;
struct RSocket { int fd; Op* o; int Open(RSocketServ&,int,int,int,RConnection&){o=0;fd=socket(AF_INET,SOCK_STREAM,0);int y=1;setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,&y,sizeof y);return fd<0?-1:0;} void Connect(TInetAddr& a,TRequestStatus& s){gConnects++;o=new Op;o->what=1;o->fd=fd;memset(&o->to,0,sizeof o->to);o->to.sin_family=AF_INET;o->to.sin_port=htons(a.Port()==443?gPort:a.Port());o->to.sin_addr.s_addr=htonl(a.Address());::Start(o,s);} void Write(const TDesC8& d,TRequestStatus& s){o=new Op;o->what=2;o->fd=fd;o->buf=(TUint8*)d.Ptr();o->len=d.iLen;::Start(o,s);} void RecvOneOrMore(TDes8& d,int,TRequestStatus& s,TSockXfrLength&){o=new Op;o->what=3;o->fd=fd;o->out=&d;::Start(o,s);} void CancelAll(){if(o)o->stop=true;} void Close(){close(fd);} };
// ---- access point list: the active connection above is used, the database is empty
struct CCommsDbTableView { size_t k; int GotoFirstRecord(){k=0;return k<gIaps.size()?0:KErrNotFound;} int GotoNextRecord(){k++;return k<gIaps.size()?0:KErrNotFound;} void ReadUintL(const TDesC8&,TUint32& v){v=gIaps[k].id;} void ReadTextL(const TDesC8& c,TDes8& d){d.Copy(TPtrC8(c.S()=="Name"?gIaps[k].name:gIaps[k].bearer));} }; struct CCommsDatabase { static CCommsDatabase* NewL(int){return new CCommsDatabase;} CCommsDbTableView* OpenTableLC(const TDesC8&){return new CCommsDbTableView;} };
enum { EDatabaseTypeIAP }; static const TUint8 IAP[]="IAP", COMMDB_ID[]="Id", COMMDB_NAME[]="Name", IAP_BEARER_TYPE[]="B";
