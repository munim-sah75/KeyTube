// The REAL sym/net.cpp and the real TLS code against a local HTTPS server, under strict Symbian rules (shim3).
#include "symnet.h"
#include "net.h"
#include <map>
__thread Thr* gMe; Thr* gUi; std::vector<Iap> gIaps; std::vector<int> gActive, gStarted; int gPanics, gThreads, gLookups, gPort, gDnsFail, gConnects; bool gLog=getenv("LOG")!=0;
int RunOp(Op* o){ TUint32 t0=Ms(); if(o->what==9) return KErrNotFound; if(o->what==8){ usleep(30000); return -30180; } if(o->what==0){ while((int)(Ms()-t0)*1000<o->us){ if(o->stop) return KErrCancel; usleep(1000); } return 0; }
  if(o->what==1){ int e=connect(o->fd,(sockaddr*)&o->to,sizeof o->to); return o->stop?KErrCancel:e?KErrCouldNotConnect:0; }
  if(o->what==2){ int n=0; while(n<o->len){ int k=send(o->fd,o->buf+n,o->len-n,MSG_NOSIGNAL); if(k<=0) return KErrDisconnected; n+=k; } return 0; }
  for(;;){ if(o->stop) return KErrCancel; pollfd p={o->fd,POLLIN,0}; if(poll(&p,1,5)>0){ int k=recv(o->fd,o->out->W(),o->out->iMax,0); if(k<=0) return KErrEof; o->out->SetLength(k); return 0; } } }
void LogF(const char* f,...){ if(!gLog&&!strstr(f,"ended")) return; std::string g=f; size_t p; va_list a; va_start(a,f); char b[3000]; while((p=g.find("%S"))!=std::string::npos) g.replace(p,2,"%s"); 
  std::vector<std::string> keep; // %S takes a descriptor: walk the arguments
  std::string o; const char* c=f; while(*c){ if(*c!='%'){o+=*c++;continue;} c++; if(*c=='S'){ o+=va_arg(a,TDesC8*)->S(); } else if(*c=='s') o+=va_arg(a,const char*); else { sprintf(b,"%d",va_arg(a,int)); o+=b; } c++; } va_end(a); printf("    | %s\n",o.c_str()); }
struct Obs : MNetObserver { struct R { int err,http,n; std::string head; std::string url; }; std::map<int,R> r; CNet* net; void NetDone(TInt id,TInt e,TInt h,const TDesC8& b){ R& x=r[id]; x.err=e;x.http=h;x.n=b.Length(); x.head=b.S().substr(0,9); x.url=net->LastUrl().S(); } } obs;
static bool Until(int id,int ms){ TUint32 t=Ms(); while((int)(Ms()-t)<ms){ if(obs.r.count(id)) return true; CActiveScheduler::Step(20); } return obs.r.count(id)>0; }
static int bad; static void Check(const char* what,bool ok){ printf("%-66s %s\n",what,ok?"ok":"FAILED"); if(!ok) bad++; }
static int State(int id,int st){ for(size_t i=0;i<gIaps.size();i++) if(gIaps[i].id==id) gIaps[i].state=st; return 0; }
static std::string Started(){ std::string s; char b[9]; for(size_t i=0;i<gStarted.size();i++){ sprintf(b,"%d ",gStarted[i]); s+=b; } gStarted.clear(); return s; }
static std::string Last(){ FILE* f=fopen((std::string(getenv("ROOT"))+"/C:/Data/KeyTube/iap.txt").c_str(),"r"); char b[9]=""; if(f){ fgets(b,9,f); fclose(f); } return b; }
static int One(CNet* n){ obs.r.clear(); int a=n->Get(TPtrC8("https://www.youtube.com/?size=500"),TPtrC8("X: y"),0); return Until(a,6000)?obs.r[a].err:-99; }
static int Iaps(){ obs.r.clear(); gActive.clear(); std::string s; int e;
  CNet* n=CNet::NewL(obs); obs.net=n; State(5,1); State(8,1); State(9,1); State(2,2);
  e=One(n); s=Started(); Check(("31 Dec: no Wi-Fi in reach: error, mobile data is NOT touched (tried "+s+")").c_str(),e==-14&&s=="5 8 9 "&&n->Offline()&&Last()=="");
  State(8,0); n->RetryNow(); e=One(n); s=Started(); Check(("OK pressed, hotspot is there now: loads (tried "+s+")").c_str(),e==0&&s=="5 8 "&&Last()=="8");
  delete n; CActiveScheduler::L().clear();
  n=CNet::NewL(obs); obs.net=n; e=One(n); s=Started(); Check("next start: the network that worked comes first",e==0&&s=="8 "); delete n; CActiveScheduler::L().clear();
  State(8,2); State(5,0); n=CNet::NewL(obs); obs.net=n; e=One(n); s=Started(); Check(("Wi-Fi without internet: the next one is used at once (tried "+s+")").c_str(),e==0&&s=="8 5 "&&Last()=="5"); delete n; CActiveScheduler::L().clear();
  State(5,1); State(8,1); State(2,0); gActive.push_back(2); n=CNet::NewL(obs); obs.net=n; e=One(n); s=Started(); Check("the phone's own mobile connection is open: still not used",e==-14&&s.find("2 ")==std::string::npos);
  n->SetMobile(ETrue); e=One(n); s=Started(); Check(("mobile data allowed: loads (tried "+s+")").c_str(),e==0&&s=="2 "&&Last()=="2");
  State(9,0); n->SetMobile(EFalse); e=One(n); s=Started(); Check(("switched off again: goes to Wi-Fi at once (tried "+s+")").c_str(),e==0&&s.find("2 ")==std::string::npos&&Last()=="9"); delete n; CActiveScheduler::L().clear();
  gActive.clear(); State(2,2); State(9,1); n=CNet::NewL(obs); obs.net=n; n->SetMobile(ETrue); e=One(n); s=Started(); Check(("mobile data allowed but dead: error, not remembered (tried "+s+")").c_str(),e==-2&&s=="9 5 8 2 "&&Last()=="9");
  State(5,0); e=One(n); s=Started(); Check(("asked again, home Wi-Fi is back: loads (tried "+s+")").c_str(),e==0&&s=="9 5 "&&Last()=="5"); delete n;
  Check("no thread ended by itself",gPanics==0); printf(bad?"=> %d FAILED\n":"=> ALL PASS\n",bad); return bad!=0; }
int main(){ gUi=Me(); FILE* f=fopen((std::string(getenv("ROOT"))+"/port").c_str(),"r"); fscanf(f,"%d",&gPort); setvbuf(stdout,0,_IONBF,0);
  { Iap t[]={{1,"easy wlan","LANBearer",1},{2,"operator internet","ModemBearer",0},{3,"operator mms","ModemBearer",0},{5,"home","LANBearer",0},{8,"hotspot","LANBearer",0},{9,"office","LANBearer",0}}; gIaps.assign(t,t+6); gActive.push_back(9); }
  if(getenv("IAPS")) return Iaps();
  CNet* n=CNet::NewL(obs); obs.net=n; TPtrC8 gz("Accept-Encoding: gzip"), none("X: y"); const int W=6000; int page=9+8*90000+2;
  int a=n->Post(TPtrC8("https://www.youtube.com/youtubei/v1/browse"),gz,TPtrC8("{}"),0); bool got=Until(a,W);
  Check("home page arrives (packed answer, first request after the start)",got&&!obs.r[a].err&&obs.r[a].n==page&&obs.r[a].head=="{\"home\":\"");
  if(!got){ printf("=> the first page never came: %d thread panic(s)\n",gPanics); return 1; }
  a=n->Get(TPtrC8("https://www.youtube.com/"),gz,0); Check("second page on the kept connection",Until(a,W)&&obs.r[a].n==page&&gConnects==1);
  char u[200]; bool ok=true; for(int i=0;i<9;i++){ sprintf(u,"https://rr%d.googlevideo.com/videoplayback?size=%d",i,100000+i); a=n->Get(TPtrC8(u),none,1,4); ok=ok&&Until(a,W)&&!obs.r[a].err&&obs.r[a].n==100000+i; } Check("nine film servers, more than the list and the lanes hold",ok);
  int l=gLookups; ok=true; for(int i=3;i<9;i++){ sprintf(u,"https://rr%d.googlevideo.com/videoplayback?size=5000",i); a=n->Get(TPtrC8(u),none,1,4); ok=ok&&Until(a,W)&&obs.r[a].n==5000; } Check("their addresses are remembered (no new name lookup)",ok&&gLookups==l);
  a=n->Get(TPtrC8("https://rr1.googlevideo.com/moved?x=1"),none,1,4); Check("redirect: body and new address",Until(a,W)&&obs.r[a].n==70000&&obs.r[a].url.find("rr7.googlevideo.com")!=std::string::npos);
  a=n->Get(TPtrC8("https://i.ytimg.com/vi/x.jpg?size=6000"),none,3); Check("small picture",Until(a,W)&&obs.r[a].n==6000);
  a=n->GetToFile(TPtrC8("https://www.youtube.com/s/player/base.js"),gz,TPtrC8("C:/pl/base.js"),EFalse,0); ok=Until(a,W)&&!obs.r[a].err; struct stat s; Check("player file to disk, unpacked",ok&&!stat((std::string(getenv("ROOT"))+"/C:/pl/base.js").c_str(),&s)&&s.st_size==page);
  a=n->Get(TPtrC8("https://www.youtube.com/missing"),none,0); Check("404 is reported",Until(a,W)&&obs.r[a].err==-5&&obs.r[a].http==404);
  TUint32 t=Ms(); a=n->Get(TPtrC8("https://rr2.googlevideo.com/hang"),none,1,2); Check("a piece that stands still is given up after 2 s, its bytes kept",Until(a,W)&&obs.r[a].err==-1002&&obs.r[a].n==1000&&Ms()-t<4000);
  a=n->Get(TPtrC8("https://rr2.googlevideo.com/v?size=800"),none,1,4); Check("and the next request works",Until(a,W)&&obs.r[a].n==800);
  a=n->Get(TPtrC8("https://rr3.googlevideo.com/close"),none,1); Until(a,W); usleep(100000); a=n->Get(TPtrC8("https://rr3.googlevideo.com/v?size=900"),none,1); Check("server closed the kept connection: asked again",Until(a,W)&&obs.r[a].n==900);
  a=n->Get(TPtrC8("https://rr4.googlevideo.com/hang"),none,1,0); for(int i=0;i<20;i++) CActiveScheduler::Step(20); n->Cancel(a); int b=n->Get(TPtrC8("https://rr5.googlevideo.com/v?size=700"),none,1); Check("cancel a running request, the next one works",Until(b,W)&&!obs.r.count(a)&&obs.r[b].n==700);
  a=n->Get(TPtrC8("https://rr6.googlevideo.com/hang"),none,2,0); for(int i=0;i<20;i++) CActiveScheduler::Step(20); b=n->Get(TPtrC8("https://www.youtube.com/?size=600"),none,0); Check("an urgent request goes first",Until(b,W)&&obs.r[b].n==600); n->Cancel(a);
  a=n->Get(TPtrC8("https://rr6.googlevideo.com/hang"),none,2,4); for(int i=0;i<20;i++) CActiveScheduler::Step(20); t=Ms(); ok=n->Cut(a); Check("a running piece is ended early, its bytes are delivered",ok&&Until(a,W)&&obs.r[a].err==-1003&&obs.r[a].n==1000&&Ms()-t<1500);
  a=n->Get(TPtrC8("https://rr6.googlevideo.com/hang"),none,1,0); for(int i=0;i<20;i++) CActiveScheduler::Step(20); b=n->Get(TPtrC8("https://rr5.googlevideo.com/v?size=700"),none,2,4); { int c=n->Get(TPtrC8("https://rr4.googlevideo.com/v?size=500"),none,1,4); Check("a waiting one cannot be ended early",!n->Cut(b)); n->SetPrio(b,1); n->Cancel(a); ok=Until(c,W)&&obs.r.count(b)&&obs.r[b].n==700; } Check("a piece that became urgent is not overtaken",ok);
  { char w[90]; TUint32 t1=Ms(); a=n->Get(TPtrC8("https://rr8.googlevideo.com/mute"),none,1,2); Until(a,9000); int d1=Ms()-t1; sprintf(w,"no answer at all, known server, 2 s allowed: given up after %d ms",d1); Check(w,obs.r[a].err==-1002&&d1<3000);
    t1=Ms(); a=n->Get(TPtrC8("https://rr8.googlevideo.com/mute"),none,1,2); Until(a,9000); d1=Ms()-t1; sprintf(w,"the same again on a new connection: after %d ms",d1); Check(w,obs.r[a].err==-1002&&d1<3000); }
#ifdef CRASH_TEST
  extern int gCrashNow; int p0=gPanics; gCrashNow=1; a=n->Get(TPtrC8("https://www.youtube.com/?size=500"),none,0); b=n->Get(TPtrC8("https://www.youtube.com/?size=400"),none,0);
  Check("network thread dies: its request gets an error",Until(a,W)&&obs.r[a].err==-8&&gPanics==p0+1); Check("the waiting request goes on with a new thread",Until(b,W)&&obs.r[b].n==400);
  a=n->Post(TPtrC8("https://www.youtube.com/youtubei/v1/browse"),gz,TPtrC8("{}"),0); Check("the home page loads again afterwards",Until(a,W)&&obs.r[a].n==page);
  bool all=true; for(int i=0;i<9;i++){ gCrashNow=1; a=n->Get(TPtrC8("https://www.youtube.com/?size=500"),none,0); if(a>0) all=all&&Until(a,W)&&obs.r[a].err==-8; gCrashNow=0; } a=n->Get(TPtrC8("https://www.youtube.com/?size=500"),none,0); Check("dies again and again: errors, never an endless wait",all&&a<0);
#else
  Check("no thread ended by itself",gPanics==0);
#endif
  t=Ms(); CActiveScheduler::Drop(n); delete n; Check("closes quickly",Ms()-t<2500); printf(bad?"=> %d FAILED\n":"=> ALL PASS\n",bad); return bad!=0; }
