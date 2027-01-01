// How even is the movement? A phone with little time to spare: every picture costs COST ms, and now and then
// something else (a download, a page) takes BUSY ms. Prints the spread of the times between shown pictures.
#include "kplayer.h"
#include <string>
#include <math.h>
volatile int gUnderruns; struct Job { int id; yt::Str url; unsigned due; }; static std::vector<Job> jobs; static int nid; static std::string files[2];
static std::string rd(const char* p){ FILE* f=fopen(p,"rb"); std::string s; char b[65536]; size_t n; while((n=fread(b,1,sizeof b,f))>0) s.append(b,n); fclose(f); return s; }
TInt CNet::Get(const TDesC8& u,const TDesC8&,TInt,TInt){ Job j; j.id=++nid; j.url=yt::Str((const char*)u.Ptr(),u.Length()); j.due=User::NTickCount()+150; jobs.push_back(j); return j.id; } void CNet::Cancel(TInt id){ for(size_t i=0;i<jobs.size();i++) if(jobs[i].id==id) jobs.erase(jobs.begin()+i--); }
static int cost, busy, skipped, sent; extern "C" int __real_e72v_decode(E72Video*,const unsigned char*,int,int,E72Frame*);
extern "C" int __wrap_e72v_decode(E72Video* v,const unsigned char* d,int n,int p,E72Frame* o){ int r=__real_e72v_decode(v,d,n,p,o); sent++; if(r==1){ static unsigned last; unsigned t=User::NTickCount(); int c=cost; if(t-last>1500){ last=t; c+=busy; } usleep(c*1000); } else skipped++; return r; }
static std::vector<unsigned> shown; struct Obs : MKPlayerObserver { void PlayerPicture(){ shown.push_back(User::NTickCount()); } } obs;
int main(int,char** v){ files[0]=rd(v[1]); files[1]=rd(v[2]); cost=atoi(v[3]); busy=atoi(v[4]); int mode=atoi(v[5]); CNet net; CKPlayer* P=CKPlayer::NewL(obs,ETrue); P->SetNet(&net); P->SetPictureSize(320,180); P->FrameRate(mode); yt::VFormat a,b; a.url="https://x/VID?x=1"; b.url="https://x/AUD?x=1"; a.width=256; a.height=144; b.durationMs=60000; P->Play(a,b,"ua",0);
  unsigned t0=User::NTickCount(); while(User::NTickCount()-t0<34000){ unsigned now=User::NTickCount(); for(size_t i=0;i<jobs.size();i++) if((int)(now-jobs[i].due)>=0){ Job j=jobs[i]; jobs.erase(jobs.begin()+i); int x,y; sscanf(strstr(j.url.c_str(),"&range="),"&range=%d-%d",&x,&y); std::string& f=files[j.url.find("VID")!=yt::Str::npos?0:1]; if(y>=(int)f.size()) y=f.size()-1; std::string s=f.substr(x,y-x+1); P->NetDone(j.id,0,206,TPtrC8((const TUint8*)s.data(),s.size())); break; } P->Poll(); usleep(15000); }
  P->Stop(); delete P; double m=0,q=0; int n=0,big=0,maxg=0; unsigned from=t0+18000; std::vector<int> g; for(size_t i=1;i<shown.size();i++) if((int)(shown[i-1]-from)>=0) g.push_back(shown[i]-shown[i-1]); for(size_t i=0;i<g.size();i++){ m+=g[i]; n++; } m/=n; for(size_t i=0;i<g.size();i++){ q+=(g[i]-m)*(g[i]-m); if(g[i]>m*1.6) big++; if(g[i]>maxg) maxg=g[i]; }
  printf("cost %2d ms, busy %3d ms, mode %d: %.1f pictures/s, time between them %.0f ms, spread %.0f ms, hitches %d, longest %d ms, left out before decoding %d%%\n",cost,busy,mode,1000/m,m,sqrt(q/n),big,maxg,100*skipped/sent); return 0; }
