// KeyTube user interface: portable C++98 (no Symbian, no STL), so the same code runs on the phone
// and in the PC preview. It draws on a Canvas, takes key presses and talks to a UiHost.
#ifndef KT_UI_H
#define KT_UI_H
#include "ytv.h"

namespace kt {
using yt::Str; using yt::Vec; using yt::VItem;

enum Font { FSmall, FBody, FBold, FTitle };
enum Key { KNone, KUp, KDown, KLeft, KRight, KOk, KMenu, KBack, KChar, KVolUp, KVolDown, KPlayPause, KNext, KPrev };

class Canvas {
public:
    virtual ~Canvas() {}
    virtual int W() = 0;
    virtual int H() = 0;
    virtual void Fill(int x, int y, int w, int h, unsigned rgb) = 0;
    virtual void Round(int x, int y, int w, int h, int r, unsigned rgb) = 0;
    virtual void Tri(int x0, int y0, int x1, int y1, int x2, int y2, unsigned rgb) = 0;
    // y = top of the line box (LineH high). Cut with "..." when wider than maxw (0 = no limit).
    virtual void Text(int font, int x, int y, const Str& s, unsigned rgb, int maxw) = 0;
    virtual int TextW(int font, const Str& s) = 0;
    virtual int LineH(int font) = 0;
    // Draws the picture (filled, centre crop) if it is loaded; else asks for it and returns false.
    virtual bool Thumb(const Str& url, int x, int y, int w, int h, bool round) = 0;
    virtual void Video(int x, int y, int w, int h) = 0;      // the current film picture
    virtual void Clip(int x, int y, int w, int h) = 0;       // w = 0: no clip
};

enum PlState { PNone, PLoading, PBuffering, PPlaying, PPaused, PEnded, PError };
struct PlayInfo {
    int state, posMs, durMs, bufMs, w, h, err;               // err: HTTP status or negative code
    bool live;                                              // a live channel: no length, no jumping
    Str text;                                               // error text
    PlayInfo() : state(PNone), posMs(0), durMs(0), bufMs(0), w(0), h(0), err(0), live(false) {}
};

class UiHost {
public:
    virtual ~UiHost() {}
    virtual int Send(const yt::Request& r, bool urgent) = 0; // > 0: id; the answer comes to Ui::Reply
    virtual void CancelReq(int id) = 0;
    virtual void AskText(const Str& title, const Str& initial) = 0;   // answer: Ui::TextEntered
    virtual void Play(const yt::VFormat& video, const yt::VFormat& audio, const Str& ua, int startMs) = 0;
    // A live channel: numbered pieces (video and audio, may have no address) or the HLS list; the player picks
    virtual void PlayLive(const yt::VFormat& video, const yt::VFormat& audio, const Str& hls, const Str& ua, int maxHeight) = 0;
    virtual void SoundOnly(bool on) = 0;                     // no picture is fetched or made; may change while playing
    virtual void FrameRate(int mode) = 0;                    // 0 automatic, 1 every picture, 2 every second one
    virtual void Pause(bool on) = 0;
    virtual void Seek(int ms) = 0;
    virtual void Stop() = 0;
    virtual void Volume(int step) = 0;                       // -1 / +1; returns nothing, see VolumeNow
    virtual int VolumeNow() = 0;                             // 0..10
    virtual void GetPlay(PlayInfo& out) = 0;
    virtual void SaveSettings(const Str& text) = 0;
    virtual void MobileData(bool allowed) = 0;               // default: Wi-Fi only
    virtual int CookieState() = 0;                           // of the last ReadCookie: 0 no file, 1 no sign-in in it, 2 fine
    virtual Str ReadCookie() = 0;                            // "" when there is no usable cookie.txt
    virtual Str CookiePath() = 0;                            // where cookie.txt belongs, for the help page
    // Solves the puzzles in signed-in film links (n values, or "s:" + signature); poll the state:
    // 0 busy (text: what it does), 1 done (answers in the same order), -1 failed
    virtual void Unlock(const Str& player, const Vec<Str>& in) = 0;
    virtual int UnlockState(Vec<Str>& out, Str& text) = 0;
    virtual long Now() = 0;                                  // unix seconds
    virtual unsigned Random() = 0;
    virtual void Exit() = 0;
    virtual void Log(const Str& line) = 0;                   // for the log file; never with the cookie
};

struct Row {
    int type, action, h, w;                                  // h, w: layout cache (w = width it was made for)
    VItem it;
    Str a, b;
    Vec<Str> lines;
    int icon;
    Row() : type(0), action(0), h(0), w(0), icon(-1) {}
};

struct Page {
    int kind, src, serial, sel, top, strip;
    Str title, arg, arg2, cont, error;
    Vec<Row> rows;
    bool loading, loaded, more;
    Page() : kind(0), src(0), serial(0), sel(0), top(0), strip(0), loading(false), loaded(false), more(false) {}
};

struct MenuItem { Str text, key; int action; MenuItem() : action(0) {} };       // key: its shortcut, shown at the right

class Ui {
public:
    Ui(UiHost& host);
    ~Ui();
    void Start(const Str& settings);
    void KeyPress(int key, unsigned ch);                     // ch: unicode for KChar
    void Reply(int id, int err, int http, const Str& body);
    void TextEntered(bool ok, const Str& text);
    bool Tick();                                             // about 4 times a second; true = redraw
    void Draw(Canvas& c);
    // When only the time moved: draws just that. r: up to 2 areas x, y, w, h that changed; returns how many.
    int DrawTime(Canvas& c, int* r);
    bool Dirty() { bool d = dirty_; dirty_ = false; return d; }
    // Where the film is on the screen; false when it is not shown (or something covers it).
    bool VideoRect(int& x, int& y, int& w, int& h) const;
    // Rows of the screen from here down lie over the film (time bar, message): the film must not be drawn there.
    int FilmBottom() const;
    // Size the film is shown at when its page is open (also while it loads); false: not visible.
    bool FilmSize(int& w, int& h) const;
    bool WantsLightOn() const;
    void Foreground(bool on);
private:
    struct Pend { int id, what, serial, tag; Str arg; };
    UiHost& host_;
    yt::Session ses_;
    Page tabs_[4];
    Vec<Page*> stack_;
    int tab_, nextSerial_;
    Vec<Pend> pend_;
    Vec<MenuItem> menu_; int menuSel_; bool menuOn_; Str menuTitle_;
    Str toast_; int toastTicks_;
    bool dirty_, timeDirty_; int ticks_, timeY_, moreEmpty_;
    int askFor_;
    // settings
    int quality_, volume_, rate_; bool mobile_, sound_; bool light_, autoplay_, history_; Str region_;
    // playing
    VItem now_; yt::VWatch watch_; bool haveWatch_, full_, zoom_;
    yt::Session play_; long playAt_; bool sesBusy_, sesWait_, sesRetried_, bot_;   // the visitor session for films (never signed in)
    Str helper_;                                             // "192.168.0.5:8099/123456" or ""
    bool viaHelper_, helperTried_, helperDown_;
    bool useLogin_, viaLogin_, loginTried_; Str sts_, playerId_, loginNote_; bool unlocking_; yt::VFormat unV_, unA_; Str unHls_; Vec<int> unWhat_; bool liveNow_, nextWanted_; int barTicks_, playTicks_;   // films with the user's own login
    int client_, retryAt_; bool playerAsked_; Str playUa_;
    int vx_, vy_, vw_, vh_;
    PlayInfo pi_;
    yt::VTracking track_; Str cpn_; int trackState_, trackFrom_; int endedTicks_;
    Vec<Str> recent_;
    int W_, H_, listY_, listH_, toastY_;

    Page& P() { return stack_.empty() ? tabs_[tab_] : *stack_.back(); }
    const Page& P() const { return stack_.empty() ? tabs_[tab_] : *stack_.back(); }
    Page* BySerial(int s);
    Page* Push(int kind, const Str& title);
    void Pop();
    void SwitchTab(int t);
    void Load(Page& p, bool fresh);
    void LoadMore(Page& p, bool urgent = true);
    int Ask(int what, const yt::Request& r, int serial, const Str& arg, bool urgent);
    void DropRequests(int serial);
    void AddItems(Page& p, const yt::VFeed& f);
    void AddRow(Page& p, int type, const Str& a, const Str& b, int action, int icon);
    void BuildYou(Page& p);
    void BuildSearch(Page& p);
    void BuildWatch(Page& p);
    void BuildSettings(Page& p);
    void BuildSignin(Page& p);
    void BuildAbout(Page& p);
    void OpenFeed(int src, const Str& title, const Str& arg, const Str& arg2);
    void OpenItem(const VItem& it);
    void OpenVideo(const VItem& it);
    void AskPlayer();
    void AskSession();
    bool SessionFresh();
    int WatchSerial() const;
    void GotPlayer(const Str& body);
    void PollUnlock();
    void StopPlaying();
    void NextClient(const Str& why);
    void PlayNext(bool automatic);
    void Search(const Str& q);
    void Do(int action);
    void Activate(Page& p);
    void OpenMenu();
    void PickMenu(const Str& title);
    void AddMenu(const Str& t, int action, const char* key = "");
    void Hotkey(unsigned ch);
    void MoreTime(int ms);
    void BuildKeys(Page& p);
    void AskDetails();
    void WakeBar();
    int BarY(int w, int h) const;                            // top of the time bar in the full view
    void PlayNow(const yt::VFormat& v, const yt::VFormat& a);
    void UseList(const Vec<Str>& solved);
    void Toast(const Str& s);
    void Save();
    void Move(int dir);
    void PlayerKey(int key, unsigned ch);
    bool Playing() const;
    bool SignedIn() const { return !ses_.cookie.empty(); }
    void Track();
    // drawing
    void Layout(Canvas& c, Row& r, int w);
    void DrawRow(Canvas& c, Page& p, Row& r, int i, int x, int y, int w);
    void DrawList(Canvas& c, Page& p, int x, int y, int w, int h);
    void DrawTop(Canvas& c, const Str& title);
    void DrawBottom(Canvas& c);
    void DrawWatch(Canvas& c);
    void DrawStrip(Canvas& c, Page& p, Row& r, bool sel, int x, int y, int w);
    void DrawMenu(Canvas& c);
    void DrawToast(Canvas& c);
    void Icon(Canvas& c, int icon, int x, int y, unsigned rgb);
    void FitVideo(int x, int y, int w, int h);
    void EnsureVisible(Canvas& c, Page& p, int w, int h);
    Str StripLabel(int i) const;
};

} // namespace kt
#endif
