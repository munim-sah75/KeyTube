// The low-memory readers must give exactly what the full readers give.
#include "ytv.h"
#include <stdio.h>
#include <stdlib.h>
using namespace yt;
static Str rd(const Str& p){ FILE* f=fopen(p.c_str(),"rb"); if(!f){printf("no %s\n",p.c_str());exit(1);} Str s; char b[65536]; size_t n; while((n=fread(b,1,sizeof b,f))>0) s.append(b,n); fclose(f); return s; }
static int bad=0;
static bool same(const VItem&a,const VItem&b){ return a.kind==b.kind&&a.id==b.id&&a.title==b.title&&a.channel==b.channel&&a.channelId==b.channelId&&a.meta==b.meta&&a.badge==b.badge&&a.thumb==b.thumb&&a.live==b.live&&a.durSecs==b.durSecs; }
static void cmp(const char* n,const Vec<VItem>&a,const Vec<VItem>&b){ bool ok=a.size()==b.size(); for(size_t i=0;ok&&i<a.size();i++) ok=same(a[i],b[i]); printf("%-18s full=%d scan=%d %s\n",n,(int)a.size(),(int)b.size(),ok?"same":"DIFFERENT"); if(!ok) bad++; }
int main(int c,char**v){ Str d=Str(v[1])+"/"; (void)c;
  const char* fs[]={"search","search_more","search_playlists","channel_videos","playlist","browse_home",0};
  for(int i=0;fs[i];i++){ Str b=rd(d+fs[i]+".json"); VFeed x,y; ParseVFeed(b,x); bool ok=ScanVFeed(b,y); cmp(fs[i],x.items,y.items); if(x.cont!=y.cont||!ok){ printf("  continuation differs / not ok\n"); bad++; } if(i==0) printf("  visitor '%s' signedOut=%d\n",VisitorOf(b).substr(0,12).c_str(),SaysSignedOut(b)); }
  Str b=rd(d+"next.json"); VWatch x,y; ParseVWatch(b,x); ScanVWatch(b,y); cmp("next (related)",x.related,y.related);
  bool ok=x.id==y.id&&x.title==y.title&&x.views==y.views&&x.channel==y.channel&&x.channelId==y.channelId&&x.subs==y.subs&&x.likes==y.likes&&x.description==y.description&&x.commentsCont==y.commentsCont&&x.shortViews==y.shortViews&&x.age==y.age;
  printf("watch page fields  %s ('%s' by '%s', %s)\n",ok?"same":"DIFFERENT",y.title.c_str(),y.channel.c_str(),y.subs.c_str()); if(!ok)bad++;
  VFeed t; Str cut=rd(d+"search.json"); printf("cut answer refused: %s\n",ScanVFeed(cut.substr(0,cut.size()/2),t)?"NO":"yes");
  Session s; s.cookie="SAPISID=abc"; s.now=1; Request r=VWatchLaterEdit(s,"abc123def45",true); printf("%s\n%s\n",r.url.c_str(),r.body.substr(0,120).c_str());
  puts(bad?"FAILED":"ALL PASS"); return bad; }
