#include "bntext.h"
#include "../bn/ktbn.h"
#include <vector>
// PC preview of the KeyTube screens: same ui.cpp as the phone, saved YouTube answers, scripted keys.
// preview W H fixtures outdir script   (script: u d l r o(ok) m(menu) b(back) t(tick x4) !name (shot) 'c (char) c)
#include "ui.h"
#include <ft2build.h>
#include FT_FREETYPE_H
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
using namespace kt;
static Str rd(const Str& p){ FILE* f=fopen(p.c_str(),"rb"); Str s; if(!f) return s; char b[65536]; size_t n; while((n=fread(b,1,sizeof b,f))>0) s.append(b,n); fclose(f); return s; }
static unsigned hashs(const Str& s){ unsigned h=2166136261u; for(size_t i=0;i<s.size();i++) h=(h^(unsigned char)s[i])*16777619u; return h; }
class PcCanvas : public Canvas { public:
  int w,h,cx,cy,cw,ch; unsigned char* px; FT_Library lib; FT_Face reg,bold; bool noThumbs;
  PcCanvas(int W_,int H_):w(W_),h(H_),cx(0),cy(0),cw(W_),ch(H_),noThumbs(false){ px=(unsigned char*)calloc(w*h,3); FT_Init_FreeType(&lib); FT_New_Face(lib,"/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed.ttf",0,&reg); FT_New_Face(lib,"/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf",0,&bold);} 
  int W(){return w;} int H(){return h;}
  void dot(int x,int y,unsigned c,int a=255){ if(x<cx||y<cy||x>=cx+cw||y>=cy+ch||x<0||y<0||x>=w||y>=h) return; unsigned char* p=px+(y*w+x)*3; for(int i=0;i<3;i++){ int v=(c>>(16-8*i))&255; p[i]=(unsigned char)(p[i]+(v-p[i])*a/255);} }
  void Fill(int x,int y,int W_,int H_,unsigned c){ for(int j=0;j<H_;j++)for(int i=0;i<W_;i++)dot(x+i,y+j,c); }
  void Round(int x,int y,int W_,int H_,int r,unsigned c){ for(int j=0;j<H_;j++)for(int i=0;i<W_;i++){ double dx=i<r?r-i-.5:i>=W_-r?i-(W_-r)+.5:0, dy=j<r?r-j-.5:j>=H_-r?j-(H_-r)+.5:0; if(dx*dx+dy*dy<=r*r) dot(x+i,y+j,c);} }
  void Tri(int x0,int y0,int x1,int y1,int x2,int y2,unsigned c){ for(int y=0;y<h;y++)for(int x=0;x<w;x++){ long a=(x1-x0)*(y-y0)-(y1-y0)*(x-x0),b=(x2-x1)*(y-y1)-(y2-y1)*(x-x1),d=(x0-x2)*(y-y2)-(y0-y2)*(x-x2); if((a>=0&&b>=0&&d>=0)||(a<=0&&b<=0&&d<=0)) dot(x,y,c);} }
  FT_Face face(int f){ static const int sz[]={10,12,12,14}; FT_Face k=f==FBold||f==FTitle?bold:reg; FT_Set_Pixel_Sizes(k,0,sz[f]); return k; }
  int LineH(int f){ static const int lh[]={13,16,16,18}; return lh[f]; }
  static unsigned next(const Str& s,size_t& i){ unsigned char c=s[i++]; if(c<0x80) return c; int n=c>=0xF0?3:c>=0xE0?2:1; unsigned u=c&(0x3F>>n); while(n--&&i<s.size()) u=u<<6|((unsigned char)s[i++]&63); return u; }
  // Bangla goes through the phone's own code (bn/), the rest through FreeType
  struct Ink { PcCanvas* c; unsigned rgb; };
  static void put(void* x,int px,int py,int w_,int h_,const unsigned char* a){ Ink* k=(Ink*)x; for(int j=0;j<h_;j++)for(int i=0;i<w_;i++) if(a[j*w_+i]) k->c->dot(px+i,py+j,k->rgb,a[j*w_+i]); }
  int TextW(int f,const Str& s){ if(!yt::HasBn(s)) return Lat(f,s); int w_=0; for(size_t i=0;i<s.size();){ bool bn; size_t e=yt::NextRun(s,i,bn); w_+=bn?ktbn_word(f,s.data()+i,e-i,0,0,0,0):Lat(f,s.substr(i,e-i)); i=e; } return w_; }
  int Lat(int f,const Str& s){ FT_Face k=face(f); int x=0; for(size_t i=0;i<s.size();){ unsigned u=next(s,i); FT_Load_Char(k,u,FT_LOAD_DEFAULT|FT_LOAD_TARGET_LIGHT); x+=k->glyph->advance.x>>6; } return x; }
  void Text(int f,int x,int y,const Str& s0,unsigned c,int maxw){ if(!yt::HasBn(s0)){ Lt(f,x,y,s0,c,maxw); return; } int lim=x+maxw,dots=Lat(f,"..."); bool cut=maxw&&TextW(f,s0)>maxw; int base=y+LineH(f)-(f==FSmall?3:4); Ink k; k.c=this; k.rgb=c;
    for(size_t i=0;i<s0.size();){ bool bn; size_t e=yt::NextRun(s0,i,bn); Str r=s0.substr(i,e-i); int rw=bn?ktbn_word(f,r.data(),r.size(),0,0,0,0):Lat(f,r); if(cut&&x+rw>lim-dots){ if(!bn) Lt(f,x,y,r,c,lim-x); else Lt(f,x,y,"...",c,0); return; } if(bn) ktbn_word(f,r.data(),r.size(),x,base,put,&k); else Lt(f,x,y,r,c,0); x+=rw; i=e; } }
  void Lt(int f,int x,int y,const Str& s0,unsigned c,int maxw){ Str s=s0; if(maxw&&TextW(f,s)>maxw){ while(s.size()&&TextW(f,s+"...")>maxw){ size_t e=s.size()-1; while(e&&((unsigned char)s[e]&0xC0)==0x80)e--; s=s.substr(0,e);} s+="..."; } FT_Face k=face(f); int base=y+LineH(f)-(f==FSmall?3:4);
    for(size_t i=0;i<s.size();){ unsigned u=next(s,i); FT_Load_Char(k,u,FT_LOAD_RENDER|FT_LOAD_TARGET_LIGHT); FT_GlyphSlot g=k->glyph; for(int r=0;r<(int)g->bitmap.rows;r++)for(int q=0;q<(int)g->bitmap.width;q++) dot(x+g->bitmap_left+q,base-g->bitmap_top+r,c,g->bitmap.buffer[r*g->bitmap.pitch+q]); x+=g->advance.x>>6; } }
  bool Thumb(const Str& u,int x,int y,int W_,int H_,bool rnd){ if(noThumbs||u.empty()) return false; unsigned q=hashs(u); int r0=60+q%140,g0=60+(q>>8)%140,b0=60+(q>>16)%140; for(int j=0;j<H_;j++)for(int i=0;i<W_;i++){ if(rnd){ double dx=i-W_/2.0+.5,dy=j-H_/2.0+.5; if(dx*dx+dy*dy>W_*W_/4.0) continue; } double d=0.55+0.45*sin(i*0.05+(q%7))*cos(j*0.07+(q>>3)%5); dot(x+i,y+j,((int)(r0*d)<<16)|((int)(g0*d)<<8)|(int)(b0*d)); } return true; }
  void Video(int x,int y,int W_,int H_){ for(int j=0;j<H_;j++)for(int i=0;i<W_;i++){ int sky=j*255/H_; unsigned c=(j<H_*0.62)?((90+sky/4)<<16|(150+sky/5)<<8|230):((60+i%9)<<16|(130-sky/6)<<8|60); double dx=i-W_*0.72,dy=j-H_*0.25; if(dx*dx+dy*dy<H_*H_*0.008) c=0xffe9a0; dot(x+i,y+j,c);} }
  void Clip(int x,int y,int W_,int H_){ if(!W_){cx=cy=0;cw=w;ch=h;} else {cx=x;cy=y;cw=W_;ch=H_;} }
  void save(const Str& p){ FILE* f=fopen(p.c_str(),"wb"); fprintf(f,"P6 %d %d 255\n",w,h); fwrite(px,1,w*h*3,f); fclose(f);} };
class FakeHost : public UiHost { public:
  Str dir,cookie,lastUa; Ui* ui; int id; struct A{int id;Str url,body;}; Vec<A> q; PlayInfo pi; bool playing; int vol; int maxPend; Str asked; bool verbose; int bots;
  FakeHost():ui(0),id(0),playing(false),vol(6),maxPend(0),verbose(false),bots(0){}
  int Send(const yt::Request& r,bool){ A a; a.id=++id; a.url=r.url; a.body=r.body; q.push_back(a); return id; }
  void CancelReq(int i){ for(size_t k=0;k<q.size();k++) if(q[k].id==i){ q.erase(q.begin()+k); return; } }
  void Pump(){ while(q.size()){ A a=q[0]; q.erase(q.begin()); Str b; const Str& u=a.url; if(getenv("NET")){ ui->Reply(a.id,atoi(getenv("NET")),0,""); continue; }
      if(u=="https://www.youtube.com/") b="..\"VISITOR_DATA\":\"CgtNEW%3D%3D\",\"INNERTUBE_CLIENT_VERSION\":\"2.20261229.01.00\",\"STS\":20450,\"jsUrl\":\"/s/player/28c28ac0/x\"..";
      else if(u.substr(0,7)=="http://"){ const char* m=getenv("HELP"); printf("helper asked: %s\n",u.c_str()); if(!m||!strcmp(m,"down")){ ui->Reply(a.id,-3,0,""); continue; } if(!strcmp(m,"code")){ ui->Reply(a.id,-5,403,""); continue; } b=rd(m); }
      else if(u.find("/player")!=Str::npos&&a.body.find("TVHTML5")!=Str::npos){ if(verbose) printf("login body: %s\n",a.body.c_str()); const char* m=getenv("LOGIN"); b=rd(m?m:"/dev/null"); }
      else if(u.find("/player")!=Str::npos&&a.body.find("\"WEB\"")==Str::npos&&bots>0){ bots--; b="{\"playabilityStatus\":{\"status\":\"LOGIN_REQUIRED\",\"reason\":\"Sign in to confirm you're not a bot\"}}"; }
      else if(u.find("/player")!=Str::npos) b=a.body.find("\"WEB\"")!=Str::npos?Str("{\"playbackTracking\":{\"videostatsPlaybackUrl\":{\"baseUrl\":\"https://s.youtube.com/api/stats/playback?a=1\"}}}"):Str("{\"playabilityStatus\":{\"status\":\"OK\"},\"videoDetails\":{\"lengthSeconds\":\"635\"},\"streamingData\":{\"adaptiveFormats\":[{\"itag\":160,\"url\":\"https://x/v\",\"mimeType\":\"video/mp4; codecs=\\\"avc1.4d400c\\\"\",\"width\":256,\"height\":144,\"fps\":30},{\"itag\":140,\"url\":\"https://x/a\",\"mimeType\":\"audio/mp4; codecs=\\\"mp4a.40.2\\\"\"}]}}");
      else if(u.find("/next")!=Str::npos) b=rd(dir+(a.body.find("continuation")!=Str::npos?"/comments.json":"/next.json"));
      else if(u.find("/search")!=Str::npos) b=rd(dir+(a.body.find("continuation")!=Str::npos?"/search_more.json":"/search.json"));
      else if(u.find("edit_playlist")!=Str::npos) b="{\"status\":\"STATUS_SUCCEEDED\"}";
      else if(u.find("/browse")!=Str::npos) b=rd(dir+(a.body.find("\"UC")!=Str::npos?"/channel_videos.json":a.body.find("FEplaylist")!=Str::npos?"/search_playlists.json":a.body.find("\"VL")!=Str::npos?"/playlist.json":"/channel_videos.json"));
      else b="{}"; ui->Reply(a.id,0,200,b);} }
  void AskText(const Str& t,const Str& i){ asked=t+"|"+i; }
  void Play(const yt::VFormat& v,const yt::VFormat& au,const Str& ua,int s){ lastUa=ua; if(verbose) printf("play with %.30s %s %s\n",ua.c_str(),v.url.c_str(),au.url.c_str()); playing=true; pi=PlayInfo(); pi.state=PPlaying; pi.posMs=s?s:83000; pi.durMs=635000; pi.bufMs=140000; pi.w=v.width; pi.h=v.height; }
  void Pause(bool on){ pi.state=on?PPaused:PPlaying; } void Seek(int ms){ pi.posMs=ms; pi.state=PPlaying; } void Stop(){ pi=PlayInfo(); }
  void Volume(int s){ vol+=s; if(vol<0)vol=0; if(vol>10)vol=10; } int VolumeNow(){return vol;} void GetPlay(PlayInfo& o){ if(getenv("N403")&&lastUa==yt::kTvUa&&pi.state==PPlaying){ pi.state=PError; pi.err=403; pi.text="YouTube refused the video data."; } if(pi.state==PPlaying) pi.posMs+=250; o=pi; }
  int unl; Vec<Str> uin; void Unlock(const Str& p,const Vec<Str>& in){ uin=in; unl=getenv("UNL")?atoi(getenv("UNL")):3; if(verbose){ printf("unlock %s",p.c_str()); for(size_t k=0;k<in.size();k++) printf(" [%s]",in[k].c_str()); puts(""); } }
  int UnlockState(Vec<Str>& o,Str& t){ if(unl>0){ unl--; t="Preparing YouTube's player 46%"; return 0; } if(unl<0){ t="Puzzle: puzzle function not found"; return -1; } o.clear(); for(size_t k=0;k<uin.size();k++) o.push_back("SOLVED="+uin[k]); return 1; }
  void PlayLive(const yt::VFormat& v,const yt::VFormat& au,const Str& hls,const Str& ua,int mh){ lastUa=ua; if(verbose) printf("LIVE play with %.30s max %d: v=%s a=%s hls=%s\n",ua.c_str(),mh,v.url.c_str(),au.url.c_str(),hls.c_str()); playing=true; pi=PlayInfo(); pi.live=true; pi.state=PPlaying; pi.posMs=12000; pi.bufMs=30000; pi.w=256; pi.h=144; }
  void SoundOnly(bool on){ if(verbose) printf("sound only %d\n",on); } void FrameRate(int m){ if(verbose) printf("frame rate %d\n",m); }
  void SaveSettings(const Str&){} Str ReadCookie(){return cookie;} int CookieState(){return cookie.empty()?(getenv("CK")?1:0):2;} void MobileData(bool on){ if(verbose) printf("mobile %d\n",on); } Str CookiePath(){return "E:\\Data\\KeyTube\\cookie.txt";} long Now(){return 1798000000;} unsigned Random(){return rand();} void Exit(){puts("exit");} void Log(const Str& l){ if(verbose) printf("log: %s\n",l.c_str()); } };
static void GetP(FakeHost& h,PlayInfo& q){ q=h.pi; }
int main(int c,char** v){ (void)c; PcCanvas cv(atoi(v[1]),atoi(v[2])); FakeHost h; h.dir=v[3]; Str out=v[4]; if(c>6) h.cookie=v[6]; Ui ui(h); h.ui=&ui; ui.Start(getenv("OLD")?"playvisitor=OLD\nplayat=1797990000\n":"theme=0\nrecent0=lofi music\nrecent1=nokia e72 review\n"); bool pump=true; if(getenv("BOTS")){ h.verbose=true; h.bots=atoi(getenv("BOTS")); }
  for(const char* s=v[5];*s;s++){ switch(*s){ case 'u':ui.KeyPress(KUp,0);break; case 'd':ui.KeyPress(KDown,0);break; case 'l':ui.KeyPress(KLeft,0);break; case 'r':ui.KeyPress(KRight,0);break; case 'o':ui.KeyPress(KOk,0);break; case 'm':ui.KeyPress(KMenu,0);break; case 'b':ui.KeyPress(KBack,0);break; case 't':for(int i=0;i<4;i++)ui.Tick();break; case 'P':pump=!pump;break;
      case 'T':{ ui.Draw(cv); ui.Dirty(); for(int i=0;i<4;i++) ui.Tick(); int r[8]; if(!ui.Dirty()){ int n=ui.DrawTime(cv,r); std::vector<unsigned char> a(cv.px,cv.px+cv.w*cv.h*3); ui.Draw(cv); int df=0; for(int y=0;y<cv.h;y++)for(int x=0;x<cv.w;x++) if(memcmp(&a[(y*cv.w+x)*3],cv.px+(y*cv.w+x)*3,3)) df++; printf("small redraw: %d areas, %d pixels differ from a full one\n",n,df); if(df>200&&!getenv("QUIET")){ PlayInfo q; GetP(h,q); printf("  state %d pos %d w %d n=%d key#%d\n",q.state,q.posMs,q.w,n,(int)(s-v[5])); cv.save(out+"/bad_full.ppm"); FILE* f=fopen((out+"/bad_small.ppm").c_str(),"wb"); fprintf(f,"P6 %d %d 255\n",cv.w,cv.h); fwrite(&a[0],1,a.size(),f); fclose(f); return 0; } } else puts("full redraw"); break; } case 'N':cv.noThumbs=!cv.noThumbs;break; case '\'':ui.KeyPress(KChar,(unsigned char)*++s);break; case 'S':ui.TextEntered(true,"nokia");break; case 'H':ui.TextEntered(true,"192.168.0.5/123456");break; case 'X':ui.TextEntered(true,"192.168.0/12");break;
      case '!':{ Str n; while(s[1]&&s[1]!='!') n+=*++s; if(s[1])s++; ui.Tick(); ui.Draw(cv); cv.save(out+"/"+n+".ppm"); break; } }
    if(pump) h.Pump(); ui.Draw(cv); }
  return 0; }
