// The phone too slow for the film: how long does the picture stand still? COST: ms per decoded picture.
#include "kplayer.h"
#include <string>
volatile int gUnderruns; struct Job { int id; yt::Str url; unsigned due; int prio; }; static std::vector<Job> jobs; static int nid; static std::string files[2]; static int prios[4];
static std::string rd(const char* p){ FILE* f=fopen(p,"rb"); std::string s; char b[65536]; size_t n; while((n=fread(b,1,sizeof b,f))>0) s.append(b,n); fclose(f); return s; }
TInt CNet::Get(const TDesC8& u,const TDesC8&,TInt pr,TInt){ Job j; j.id=++nid; j.url=yt::Str((const char*)u.Ptr(),u.Length()); j.due=User::NTickCount()+250; j.prio=pr; prios[pr]++; jobs.push_back(j); return j.id; }
void CNet::Cancel(TInt id){ for(size_t i=0;i<jobs.size();i++) if(jobs[i].id==id) jobs.erase(jobs.begin()+i--); }
static int cost; extern "C" int __real_e72v_decode(E72Video*,const unsigned char*,int,int,E72Frame*);
extern "C" int __wrap_e72v_decode(E72Video* v,const unsigned char* d,int n,int p,E72Frame* o){ int r=__real_e72v_decode(v,d,n,p,o); if(r==1) usleep(cost*1000); return r; }
static unsigned last; static int pics,maxgap,late; static CKPlayer* P; struct Obs : MKPlayerObserver { void PlayerPicture(){ unsigned n=User::NTickCount(); if(pics++&&(int)(n-last)>maxgap) maxgap=n-last; last=n; } } obs;
int main(int,char** v){ files[0]=rd(v[1]); files[1]=rd(v[2]); cost=atoi(getenv("COST")); CNet net; P=CKPlayer::NewL(obs,ETrue); P->SetNet(&net); P->SetPictureSize(320,180); yt::VFormat a,b; a.url="https://x/VID?x=1"; b.url="https://x/AUD?x=1"; a.width=256; a.height=144; a.fps=25; b.durationMs=60000; P->Play(a,b,"ua",0);
  unsigned t0=User::NTickCount(); int full=320; while(User::NTickCount()-t0<30000){ unsigned now=User::NTickCount(); for(size_t i=0;i<jobs.size();i++) if((int)(now-jobs[i].due)>=0){ Job j=jobs[i]; jobs.erase(jobs.begin()+i); int x,y; sscanf(strstr(j.url.c_str(),"&range="),"&range=%d-%d",&x,&y); std::string& f=files[j.url.find("VID")!=yt::Str::npos?0:1]; if(y>=(int)f.size()) y=f.size()-1; std::string s=f.substr(x,y-x+1); P->NetDone(j.id,0,206,TPtrC8((const TUint8*)s.data(),s.size())); break; }
    int w=((now-t0)/4000)&1?116:320; if(w!=full){ full=w; P->SetPictureSize(w,w*9/16); } P->Poll(); usleep(10000); }
  kt::PlayInfo i; P->Get(i); printf("COST %d ms: %d pictures in 30 s, longest standstill %d ms, film at %d ms, sound gaps %d; requests first class %d, in line %d\n",cost,pics,maxgap,i.posMs,gUnderruns,prios[1],prios[2]); P->Stop(); delete P; return 0; }
