// unlock_test <dir with aaaaaaaa.js, bbbbbbbb.js> : the phone's unlock code with a fake network
#include "unlock.h"
#include "net.h"
#include "log.h"
int gAllocLeft=-1,gDiskLeft=-1; __thread bool gInThread; static std::string dir; static int nid,job,gets; static std::string url,path; static int fail; static CUnlock* U;
TInt CNet::GetToFile(const TDesC8& u,const TDesC8&,const TDesC& p,TBool,TInt,TInt){ url=u.s(); path=real(p); gets++; return job=++nid; } void CNet::Cancel(TInt){job=0;}
static void deliver(){ if(!job) return; int id=job; job=0; if(fail){ U->NetDone(id,-5,fail); return; } std::string k=url.substr(url.find("/player/")+8,8); std::string c="cp "+dir+"/"+k+".js '"+path+"'"; if(system(c.c_str())) abort(); U->NetDone(id,0,200); }
static int bad,before; static void go(const char* what,int want,const char* n1,const char* n2,const char* e1,const char* e2,int wantGets){ yt::Vec<yt::Str> o; yt::Str a,b,t,last; int g=before; unsigned t0=User::NTickCount(); int r; std::string seen; while(!(r=U->State(o,t))){ if(!(t==last)){ if(seen.size()<200) seen+=std::string(t.c_str())+" | "; last=t; } deliver(); usleep(3000); if(User::NTickCount()-t0>100000){ puts("HANGS"); exit(1);} }
  if(o.size()>1){ a=o[0]; b=o[1]; }
  bool ok=r==want&&(r<0||(a==e1&&b==e2))&&(wantGets<0||gets-g==wantGets); if(!ok) bad++; printf("%s %s: %d '%s' '%s' %s, downloads %d, %d ms\n    %s\n",ok?"ok   ":"WRONG",what,r,a.c_str(),b.c_str(),r<0?t.c_str():"",gets-g,(int)(User::NTickCount()-t0),seen.c_str()); (void)n1;(void)n2; }
static yt::Vec<yt::Str> V(const char* a,const char* b){ yt::Vec<yt::Str> v; v.push_back(a); v.push_back(b); return v; }
#define GO(w,want,id,n1,n2,e1,e2,g) before=gets; U->Start(id,V(n1,n2)); go(w,want,n1,n2,e1,e2,g)
int main(int,char** v){ dir=v[1]; const char *A1=v[2],*A2=v[3],*B1=v[4],*N1="rYKKd90cGmViBQaX",*N2="aaBBccDDeeFF1234"; CNet net; U=new CUnlock(&net); char c[600]; sprintf(c,"rm -rf %s; mkdir -p %s",getenv("ROOT"),getenv("ROOT")); if(system(c)) return 1;
  GO("first film",1,"aaaaaaaa",N1,N2,A1,A2,1); GO("same player again",1,"aaaaaaaa",N1,N1,A1,A1,0); GO("other film",1,"aaaaaaaa",N2,N1,A2,A1,0);
  if(v[5]){ std::string S="s:"+std::string(v[5]); GO("a locked link",1,"aaaaaaaa",N1,S.c_str(),A1,v[6],0); yt::Vec<yt::Str> q=V(N1,N2); q.push_back(S.c_str()); q.push_back(N1); U->Start("aaaaaaaa",q); yt::Vec<yt::Str> o; yt::Str t; while(!U->State(o,t)) usleep(2000); bool ok=o.size()==4&&o[0]==A1&&o[1]==A2&&o[2]==v[6]&&o[3]==A1; if(!ok) bad++; puts(ok?"ok    four at once":"WRONG four at once"); }
  GO("YouTube has a new player",1,"bbbbbbbb",N1,N1,B1,B1,1); sprintf(c,"ls -la %s/E:/Data/KeyTube/player",getenv("ROOT")); if(system(c)) return 1;
  sprintf(c,"truncate -s 3000 %s/E:/Data/KeyTube/player/bbbbbbbb.bin",getenv("ROOT")); if(system(c)) return 1; GO("damaged saved file",1,"bbbbbbbb",N1,N1,B1,B1,1);
  fail=404; GO("download fails",-1,"aaaaaaaa",N1,N1,"","",1); fail=0; GO("then works",1,"aaaaaaaa",N1,N1,A1,A1,1);
  gAllocLeft=300000; sprintf(c,"rm %s/E:/Data/KeyTube/player/*",getenv("ROOT")); if(system(c)) return 1; GO("no memory",-1,"aaaaaaaa",N1,N1,"","",1); gAllocLeft=-1; GO("memory is back",1,"aaaaaaaa",N1,N1,A1,A1,-1);
  if(system(c)) return 1; gDiskLeft=2000; GO("memory card full",1,"aaaaaaaa",N1,N1,A1,A1,-1); gDiskLeft=-1; GO("space again",1,"aaaaaaaa",N1,N1,A1,A1,-1);
  if(system(c)) return 1; U->Start("aaaaaaaa",V(N1,N1)); deliver(); usleep(1000); GO("another film while busy",1,"aaaaaaaa",N2,N2,A2,A2,-1); U->Start("aaaaaaaa",V(N1,N1)); GO("another player while busy",1,"bbbbbbbb",N1,N1,B1,B1,1);
  U->Start("cccccccc",V(N1,N1)); GO("changes mind before the download ends",1,"aaaaaaaa",N1,N1,A1,A1,-1); GO("script without the puzzle",-1,"dddddddd",N1,N1,"","",1); GO("bad name",-1,"xx",N1,N1,"","",0); delete U; puts(bad?"FAILED":"ALL PASS"); return bad; }
