// KeyTube user interface, see ui.h. Copyright: MIT, see LICENSE.
#include "ui.h"
#include "licences.h"
#include "bntext.h"
#include "version.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace kt {
using namespace yt;

// ---------------------------------------------------------------- constants
enum { TabHome, TabSearch, TabSubs, TabYou, TabCount };
enum PageKind { PkFeed, PkSearch, PkYou, PkWatch, PkComments, PkSettings, PkText };
enum Source { SrcNone, SrcHome, SrcPopular, SrcSearch, SrcSubs, SrcHistory, SrcLater, SrcLiked, SrcPlaylists,
              SrcChannel, SrcPlaylist, SrcLive };
enum RowType { RtVideo, RtPlaylist, RtChannel, RtAction, RtText, RtHeader, RtStrip, RtComment, RtTitle, RtKey };
enum What { WqFeed, WqMore, WqNext, WqPlayer, WqComments, WqLike, WqSub, WqLater, WqTrack, WqPing, WqPing2, WqSession };
enum Ico { IcHome, IcSearch, IcSubs, IcYou, IcHistory, IcLater, IcLike, IcList, IcGear, IcKey, IcInfo, IcPlay,
           IcPause, IcBell, IcComment, IcNext, IcHd, IcDown, IcCount };
enum Act {
    AcNone, AcRefresh = 100, AcSettings, AcSignin, AcAbout, AcExit, AcHistory, AcLater, AcLiked, AcPlaylists,
    AcOpen, AcAddLater, AcRemoveLater, AcGoChannel, AcSearchNew, AcComments, AcLike, AcDislike, AcSubscribe,
    AcQuality, AcAutoplay, AcTheme, AcHistoryOn, AcRegion, AcReload, AcFull, AcDetails, AcNextVideo, AcStop,
    AcTopics, AcFilter, AcClearRecent, AcZoom, AcDescr, AcRestart, AcNowPlaying, AcHelper, AcLoginPlay,
    AcKeys, AcLive, AcSound, AcRate, AcMobile, AcLicences,
    AcTopic0 = 200, AcFilter0 = 230, AcQuality0 = 250, AcRate0 = 260, AcRegion0 = 270, AcRecent0 = 300
};
enum { AskNone, AskSearch, AskHelper };

static const char* const kTopicNames[] = { "Popular", "Music", "Bangla", "News", "Sports", "Comedy", "Gaming", "Trailers", "Tech", "Learning" };
static const char* const kTopicQuery[] = { "trending", "official music video", "bangla natok", "bangla news", "sports highlights",
                                           "comedy", "gaming", "official trailer", "tech review", "science documentary" };
const int kTopics = sizeof(kTopicNames) / sizeof(kTopicNames[0]);
static const char* const kFilterNames[] = { "All", "Videos", "Channels", "Playlists", "Today", "This week", "Live now", "Under 4 minutes", "Over 20 minutes" };
static const char* const kFilterKeys[] = { "", "videos", "channels", "playlists", "today", "week", "live", "short", "long" };
const int kFilters = sizeof(kFilterNames) / sizeof(kFilterNames[0]);
static const int kQuality[] = { 144, 240, 360 };
static const char* const kRegions[] = { "BD", "IN", "US", "GB" };
// what the page "Live channels" searches for, and its topics
static const char* const kLiveQuery[] = { "bangla news live tv", "hindi news live tv", "news live tv", "uk news live tv" };
static const char* const kRateNames[] = { "Automatic", "Full", "Half" };
static const char* const kRegionNames[] = { "Bangladesh", "India", "United States", "United Kingdom" };

struct Theme { unsigned bg, bar, sel, line, text, sub, accent, chip, chipText, box; };
static const Theme kDark = { 0x0f0f0f, 0x1a1a1a, 0x303030, 0x2a2a2a, 0xf4f4f4, 0xaaaaaa, 0xf03a3a, 0x303030, 0xf4f4f4, 0x242424 };
static const Theme kLight = { 0xffffff, 0xf4f4f4, 0xdcdcdc, 0xe2e2e2, 0x101010, 0x5c5c5c, 0xd81f26, 0xe8e8e8, 0x101010, 0xffffff };
static const Theme* T = &kDark;

// 13 x 13 pixel icons
static const char* const kIcons[IcCount][13] = {
 {"      #      ","     ###     ","    ## ##    ","   ##   ##   ","  ##     ##  "," ##       ## ","###       ###"," ##       ## "," ##  ###  ## "," ##  ###  ## "," ##  ###  ## "," ########### ","             "},
 {"   #####     ","  ##   ##    "," ##     ##   ","##       ##  ","##       ##  ","##       ##  ","##       ##  "," ##     ##   ","  ##   ###   ","   ##### ##  ","          ## ","           ##","             "},
 {"  #########  ","             "," ########### ","             ","#############","##         ##","##   ##    ##","##   ####  ##","##   ##### ##","##   ####  ##","##   ##    ##","##         ##","#############"},
 {"    #####    ","   ##   ##   ","  ##     ##  ","  ##     ##  ","  ##     ##  ","   ##   ##   ","    #####    ","             ","  #########  "," ##       ## ","##         ##","##         ##","#############"},
 {"    #####    ","  ##     ##  "," ##   #   ## "," #    #    # ","##    #    ##","#     #     #","#     ####  #","#           #","##         ##"," #         # "," ##       ## ","  ##     ##  ","    #####    "},
 {"#############","#############"," #         # ","  #       #  ","   #     #   ","    #####    ","     ###     ","    # # #    ","   #  #  #   ","  #  ###  #  "," #  #####  # ","#############","#############"},
 {"      ##     ","      ##     ","     ###     ","     ##      ","    #########","### ##      #","### ##     ##","### #      # ","### #     ## ","### #     #  ","### #    ##  ","### #######  ","             "},
 {"#############","             ","#############","             ","#############","             ","########     ","         #   ","########  ## ","         ### ","         ##  ","         #   ","             "},
 {"     ###     ","  #  ###  #  "," ########### ","  ###   ###  ","  ##     ##  ","###       ###","###       ###","###       ###","  ##     ##  ","  ###   ###  "," ########### ","  #  ###  #  ","     ###     "},
 {"             ","  ###        "," ## ##       ","##   ##      ","##   ########","##   ########"," ## ##  ## ##","  ###   ## ##","             ","             ","             ","             ","             "},
 {"    #####    ","  ##     ##  "," #   ###   # "," #   ###   # ","#           #","#   ####    #","#     ##    #","#     ##    #","#     ##    #"," #    ##   # "," #  ###### # ","  ##     ##  ","    #####    "},
 {"             ","  ##         ","  ####       ","  ######     ","  ########   ","  ########## ","  ###########","  ########## ","  ########   ","  ######     ","  ####       ","  ##         ","             "},
 {"             "," ####   #### "," ####   #### "," ####   #### "," ####   #### "," ####   #### "," ####   #### "," ####   #### "," ####   #### "," ####   #### "," ####   #### "," ####   #### ","             "},
 {"      #      ","     ###     ","   ##   ##   ","  ##     ##  ","  #       #  ","  #       #  ","  #       #  ","  #       #  "," ##       ## ","##         ##","#############","     ###     ","      #      "},
 {"#############","#           #","#           #","#  #######  #","#           #","#  #######  #","#           #","#           #","####   ######","   #  #      ","   # #       ","   ##        ","   #         "},
 {"             "," ##       ## "," ####     ## "," ######   ## "," ######## ## "," ########### "," ########### "," ########### "," ######## ## "," ######   ## "," ####     ## "," ##       ## ","             "},
 {"#############","#           #","# # #  ##   #","# # #  # #  #","# ###  # #  #","# # #  # #  #","# # #  ##   #","#           #","#############","             ","             ","             ","             "},
 {"      #      ","      #      ","      #      ","      #      ","      #      ","  #   #   #  ","   #  #  #   ","    # # #    ","     ###     ","      #      ","             "," ########### ","             "},
};

// ---------------------------------------------------------------- helpers
// QWERTY phones: the letters that carry the digits count as the digits, so Fn is not needed
static unsigned Digit(unsigned ch) {
    static const char from[] = "rtyfghvbnmuj", to[] = "1234567890*#";
    unsigned l = ch >= 'A' && ch <= 'Z' ? ch | 32 : ch;
    for (int i = 0; from[i]; i++) if (l == (unsigned)from[i]) return (unsigned)to[i];
    return l;
}
static Str Num(long v) { char b[24]; sprintf(b, "%ld", v); return b; }
static Str TimeText(int ms) {
    int s = ms / 1000; if (s < 0) s = 0;
    char b[24];
    if (s >= 3600) sprintf(b, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else sprintf(b, "%d:%02d", s / 60, s % 60);
    return b;
}
static Str Times(const PlayInfo& p) { return p.live ? Str(p.state == PEnded ? "Channel ended" : "LIVE") : TimeText(p.posMs) + " / " + TimeText(p.durMs); }
static Str Small(const Str& videoId) { return "https://i.ytimg.com/vi/" + videoId + "/default.jpg"; }
static Str Medium(const Str& videoId) { return "https://i.ytimg.com/vi/" + videoId + "/mqdefault.jpg"; }
static Str JoinDot(const Str& a, const Str& b) { return a.empty() ? b : b.empty() ? a : a + " \xC2\xB7 " + b; }

// Splits text into lines of at most w pixels (words, then characters; '\n' starts a new line).
static void Wrap(Canvas& c, int font, const Str& s, int w, int maxLines, Vec<Str>& out) {
    out.clear();
    size_t i = 0, n = s.size();
    while (i < n && (int)out.size() < maxLines) {
        if ((int)out.size() == maxLines - 1) {              // last line: everything left, cut by Text()
            size_t e = s.find('\n', i);
            out.push_back(s.substr(i, e == Str::npos ? Str::npos : e - i));
            return;
        }
        size_t end = i, lastSpace = 0, p = i;
        bool nl = false;
        int width = 0;
        while (p < n) {
            if (s[p] == '\n') { nl = true; break; }
            size_t q = p + 1;
            while (q < n && ((unsigned char)s[q] & 0xC0) == 0x80) q++;
            bool bn = yt::BnAt(s.data(), n, p);              // Bangla letters join: a word is measured and kept whole
            if (bn) q = yt::NextRun(s, p, bn);
            // measure word by word: cheap enough and exact at the edges
            width += c.TextW(font, s.substr(p, q - p));
            if (width > w && p > i) break;
            if (s[p] == ' ') lastSpace = p;
            p = q;
        }
        end = p;
        size_t next = nl ? p + 1 : p;
        if (!nl && p < n && lastSpace > i) { end = lastSpace; next = lastSpace + 1; }
        out.push_back(s.substr(i, end - i));
        i = next;
    }
}

static Str Get(const Str& text, const char* key) {
    Str k = Str(key) + "=";
    size_t p = 0;
    while (p < text.size()) {
        size_t e = text.find('\n', p);
        if (e == Str::npos) e = text.size();
        if (e - p >= k.size() && text.substr(p, k.size()) == k) return text.substr(p + k.size(), e - p - k.size());
        p = e + 1;
    }
    return "";
}

// ---------------------------------------------------------------- life
Ui::Ui(UiHost& h) : host_(h), tab_(0), nextSerial_(1), menuSel_(0), menuOn_(false), toastTicks_(0), dirty_(true), timeDirty_(false),
    ticks_(0), askFor_(AskNone), quality_(144), volume_(6), rate_(0), mobile_(false), sound_(false), light_(false), autoplay_(true), history_(true), region_("BD"),
    haveWatch_(false), full_(true), zoom_(false), playAt_(0), sesBusy_(false), sesWait_(false), sesRetried_(false), bot_(false), viaHelper_(false), helperTried_(false), helperDown_(false), useLogin_(true), viaLogin_(false), loginTried_(false), unlocking_(false), liveNow_(false), nextWanted_(false), barTicks_(0), playTicks_(0), client_(0), retryAt_(0), playerAsked_(false), vx_(0), vy_(0), vw_(0), vh_(0),
    trackState_(0), trackFrom_(0), endedTicks_(0), W_(320), H_(240), listY_(0), listH_(1), toastY_(0) { timeY_ = moreEmpty_ = 0;}

Ui::~Ui() { for (size_t i = 0; i < stack_.size(); i++) delete stack_[i]; }

void Ui::Start(const Str& st) {
    int q = atoi(Get(st, "quality").c_str());
    if (q == 144 || q == 240 || q == 360) quality_ = q;
    light_ = Get(st, "light") == "1";
    rate_ = atoi(Get(st, "rate").c_str());
    if (rate_ < 0 || rate_ > 2) rate_ = 0;
    host_.FrameRate(rate_);
    mobile_ = Get(st, "mobile") == "1";
    host_.MobileData(mobile_);
    autoplay_ = Get(st, "autoplay") != "0";
    history_ = Get(st, "history") != "0";
    if (Get(st, "region").size() == 2) region_ = Get(st, "region");
    ses_.visitor = Get(st, "visitor");
    play_.visitor = Get(st, "playvisitor");
    helper_ = Get(st, "helper");
    useLogin_ = Get(st, "loginplay") != "0";
    sts_ = Get(st, "sts"); playerId_ = Get(st, "playerid");
    play_.version = Get(st, "playversion");
    playAt_ = atol(Get(st, "playat").c_str());
    for (int i = 0; i < 8; i++) { Str r = Get(st, ("recent" + Num(i)).c_str()); if (!r.empty()) recent_.push_back(r); }
    T = light_ ? &kLight : &kDark;
    SetVRegion(region_.c_str());
    ses_.cookie = host_.ReadCookie();
    static const char* const names[] = { "KeyTube", "Search", "Subscriptions", "You" };
    static const int kinds[] = { PkFeed, PkSearch, PkFeed, PkYou };
    for (int i = 0; i < TabCount; i++) { tabs_[i].kind = kinds[i]; tabs_[i].title = names[i]; tabs_[i].serial = nextSerial_++; }
    tabs_[TabHome].src = SignedIn() ? SrcHome : SrcPopular;
    tabs_[TabHome].arg = "trending";
    tabs_[TabSubs].src = SrcSubs;
    BuildSearch(tabs_[TabSearch]);
    BuildYou(tabs_[TabYou]);
    Load(tabs_[TabHome], true);
    if (!SessionFresh()) AskSession();
    dirty_ = true;
}

void Ui::Save() {
    Str s = "quality=" + Num(quality_) + "\nrate=" + Num(rate_) + "\nmobile=" + (mobile_ ? "1" : "0") + "\nlight=" + (light_ ? "1" : "0") + "\nautoplay=" + (autoplay_ ? "1" : "0") +
            "\nhistory=" + (history_ ? "1" : "0") + "\nregion=" + region_ + "\nvisitor=" + ses_.visitor +
            "\nplayvisitor=" + play_.visitor + "\nplayversion=" + play_.version + "\nplayat=" + Num(playAt_) + "\nhelper=" + helper_ +
            "\nloginplay=" + (useLogin_ ? "1" : "0") + "\nsts=" + sts_ + "\nplayerid=" + playerId_ + "\n";
    for (size_t i = 0; i < recent_.size() && i < 8; i++) s += "recent" + Num((long)i) + "=" + recent_[i] + "\n";
    host_.SaveSettings(s);
}

Page* Ui::BySerial(int s) {
    for (int i = 0; i < TabCount; i++) if (tabs_[i].serial == s) return &tabs_[i];
    for (size_t i = 0; i < stack_.size(); i++) if (stack_[i]->serial == s) return stack_[i];
    return 0;
}

Page* Ui::Push(int kind, const Str& title) {
    Page* p = new Page;
    p->kind = kind; p->title = title; p->serial = nextSerial_++;
    stack_.push_back(p);
    dirty_ = true;
    return p;
}

void Ui::DropRequests(int serial) {
    for (size_t i = 0; i < pend_.size();) {
        if (pend_[i].serial == serial) { host_.CancelReq(pend_[i].id); pend_.erase(pend_.begin() + i); }
        else i++;
    }
}

void Ui::Pop() {
    if (stack_.empty()) return;
    Page* p = stack_.back();
    if (p->kind == PkWatch) StopPlaying();
    DropRequests(p->serial);
    stack_.pop_back();
    delete p;
    dirty_ = true;
}

void Ui::SwitchTab(int t) {
    tab_ = (t + TabCount) % TabCount;
    Page& p = tabs_[tab_];
    if (tab_ == TabSubs && !SignedIn() && p.rows.empty()) {
        AddRow(p, RtText, "Sign in to see videos from the channels you follow.", "", 0, -1);
        AddRow(p, RtAction, "How to sign in", "One time, with your PC", AcSignin, IcKey);
        p.sel = 1;
    } else if (p.kind == PkFeed && !p.loaded && !p.loading) Load(p, true);
    dirty_ = true;
}

void Ui::Toast(const Str& s) { toast_ = s; toastTicks_ = 12; dirty_ = true; }

// ---------------------------------------------------------------- requests
int Ui::Ask(int what, const Request& r, int serial, const Str& arg, bool urgent) {
    int id = host_.Send(r, urgent);
    if (id <= 0) return 0;
    Pend p; p.id = id; p.what = what; p.serial = serial; p.tag = 0; p.arg = arg;
    pend_.push_back(p);
    return id;
}

void Ui::Load(Page& p, bool fresh) {
    Request r;
    ses_.now = host_.Now();
    switch (p.src) {
    case SrcHome: r = VHomeRequest(ses_); break;
    case SrcPopular: r = VSearchRequest(ses_, p.arg, "popular"); break;
    case SrcSearch: r = VSearchRequest(ses_, p.arg, p.arg2); break;
    case SrcSubs: r = VSubscriptionsRequest(ses_); break;
    case SrcHistory: r = VHistoryRequest(ses_); break;
    case SrcLater: r = VWatchLaterRequest(ses_); break;
    case SrcLiked: r = VLikedRequest(ses_); break;
    case SrcPlaylists: r = VPlaylistsRequest(ses_); break;
    case SrcLive: r = VSearchRequest(ses_, p.arg, "live"); break;
    case SrcChannel: r = VChannelVideosRequest(ses_, p.arg); break;
    case SrcPlaylist: r = VPlaylistRequest(ses_, p.arg); break;
    default: return;
    }
    DropRequests(p.serial);
    if (fresh) { p.rows.clear(); p.sel = 0; p.top = 0; }
    p.error = ""; p.cont = ""; p.more = false;
    p.loading = Ask(WqFeed, r, p.serial, "", true) > 0;
    if (!p.loading) p.error = "The network could not be started.";
    dirty_ = true;
}

void Ui::LoadMore(Page& p, bool urgent) {
    if (p.more || p.loading || p.cont.empty()) return;
    ses_.now = host_.Now();
    const char* ep = p.kind == PkWatch || p.kind == PkComments ? "next" :
                     p.src == SrcSearch || p.src == SrcPopular || p.src == SrcLive ? "search" : "browse";
    p.more = Ask(p.kind == PkComments ? WqComments : WqMore, VMoreRequest(ses_, ep, p.cont), p.serial, "", urgent) > 0;
    p.cont = "";
    dirty_ = true;
}

void Ui::AddRow(Page& p, int type, const Str& a, const Str& b, int action, int icon) {
    Row r; r.type = type; r.a = a; r.b = b; r.action = action; r.icon = icon;
    p.rows.push_back(r);
}

void Ui::AddItems(Page& p, const VFeed& f) {
    for (size_t i = 0; i < f.items.size(); i++) {
        const VItem& it = f.items[i];
        if (it.kind == VKOther || (p.kind == PkWatch && it.id == now_.id)) continue;
        bool dup = false;                                   // Home repeats videos over its pages
        for (size_t k = p.rows.size(); k > 0 && !dup && p.rows.size() - k < 60; k--)
            dup = p.rows[k - 1].type <= RtChannel && p.rows[k - 1].it.id == it.id;
        if (dup && p.src != SrcPlaylist) continue;
        Row r;
        r.type = it.kind == VKVideo ? RtVideo : it.kind == VKPlaylist ? RtPlaylist : RtChannel;
        r.it = it;
        p.rows.push_back(r);
    }
    p.cont = f.cont;
}

static Str ErrorText(int err, int http, bool mobile) {
    if (err == -14 && !mobile) return "No Wi-Fi. Check that a saved Wi-Fi network is in reach, then press OK to try again. Mobile data can be allowed in You > Settings > Connection.";
    if (err == -14 || err == -2 || err == -3) return "No internet connection. Check the connection, then press OK to try again.";
    if (err == -8) return "The connection was lost. Press OK to try again.";
    if (err == -4) return "A secure connection could not be made. Check the date and time of the phone.";
    if (err == -12) return "The connection is too slow. Press OK to try again.";
    if (err == -5 && (http == 401 || http == 403)) return "YouTube refused the request (" + Num(http) + ").";
    if (err == -5) return "YouTube answered with error " + Num(http) + ". Press OK to try again.";
    return "Could not load (error " + Num(err) + "). Press OK to try again.";
}

void Ui::Reply(int id, int err, int http, const Str& body) {
    size_t k = 0;
    while (k < pend_.size() && pend_[k].id != id) k++;
    if (k == pend_.size()) return;
    Pend q = pend_[k];
    pend_.erase(pend_.begin() + k);
    Page* p = BySerial(q.serial);
    dirty_ = true;
    if (!err && ses_.visitor.empty()) {
        ses_.visitor = VisitorOf(body);
        if (!ses_.visitor.empty()) Save();
    }
    switch (q.what) {
    case WqFeed: case WqMore: {
        if (!p) return;
        bool more = q.what == WqMore;
        p->loading = false; p->more = false;
        if (err) {
            if (more) Toast("Could not load more");
            else p->error = ErrorText(err, http, mobile_);
            return;
        }
        VFeed f;
        bool ok = ScanVFeed(body, f);
        bool wantsAccount = p->src == SrcHome || p->src == SrcSubs || p->src == SrcHistory || p->src == SrcLater ||
                            p->src == SrcLiked || p->src == SrcPlaylists;
        if (!more) p->loaded = true;
        size_t had = p->rows.size();
        AddItems(*p, f);
        host_.Log("list: " + Num((long)f.items.size()) + " items, " + Num((long)(p->rows.size() - had)) + " new, " + (p->cont.empty() ? "no more" : "more"));
        // an answer with nothing new in it: ask for the next one, a few times
        if (p->rows.size() > had) moreEmpty_ = 0;
        else if (more && moreEmpty_ < 3 && !p->cont.empty()) { moreEmpty_++; LoadMore(*p); }
        if (!more && p->rows.empty()) {
            if (wantsAccount && SaysSignedOut(body)) {
                if (p->src == SrcHome) {                    // still show something useful
                    p->src = SrcPopular;
                    Toast("Sign-in has expired: showing popular videos");
                    Load(*p, true);
                } else p->error = "Your sign-in has expired. Copy a new cookie.txt to the phone (You > Sign in).";
            } else p->error = !ok ? "The answer was cut off. Press OK to try again." :
                              p->src == SrcHome ? "Your Home feed is empty. Watch a few videos first." : "Nothing here.";
        }
        break; }
    case WqNext:
        if (!p || p->kind != PkWatch || q.arg != now_.id) return;
        p->loading = false;
        if (!err) {
            watch_ = VWatch();
            haveWatch_ = ScanVWatch(body, watch_);
            if (now_.title.empty()) now_.title = watch_.title;
            if (now_.channel.empty()) now_.channel = watch_.channel;
            if (now_.channelId.empty()) now_.channelId = watch_.channelId;
        }
        if (!haveWatch_) p->error = "Details could not be loaded.";
        BuildWatch(*p);
        host_.Log("details: " + Num((long)watch_.related.size()) + " up next, " + (watch_.relatedCont.empty() ? "no more" : "more"));
        if (haveWatch_ && watch_.related.size() < 10) LoadMore(*p, false);      // signed in, YouTube sends only a few at first
        break;
    case WqPlayer:
        if (!p || q.arg != now_.id) return;
        playerAsked_ = false;
        if (viaHelper_ && err) {
            host_.Log("helper: error " + Num(err) + " http " + Num(http));
            if (http == 403) { pi_.state = PError; pi_.text = "The helper says the code is wrong. Check it in Settings."; }
            else { helperDown_ = true; AskPlayer(); }
        } else if (err == -5) NextClient("HTTP " + Num(http));
        else if (err) { pi_.state = PError; pi_.text = ErrorText(err, http, mobile_); }
        else GotPlayer(body);
        break;
    case WqSession: {
        sesBusy_ = false;
        Str v, ver;
        if (!err) { ParseVSession(body, v, ver); ParseVPlayerIds(body, sts_, playerId_); }
        if (!v.empty()) { play_.visitor = v; play_.version = ver; playAt_ = host_.Now(); if (!ver.empty()) ses_.version = ver; Save(); }
        host_.Log(v.empty() ? "session: failed, error " + Num(err) + " http " + Num(http) : "session: new, web version " + ver + ", player " + playerId_ + ", sts " + sts_);
        if (sesWait_) {
            Page* w = 0;
            for (size_t i = 0; i < stack_.size(); i++) if (stack_[i]->kind == PkWatch) w = stack_[i];
            if (w && pi_.state == PLoading) AskPlayer();      // sesWait_ still set: goes on even without a session
            sesWait_ = false;
        }
        break; }
    case WqComments: {
        if (!p) return;
        p->loading = false; p->more = false;
        if (err) { if (p->rows.empty()) p->error = ErrorText(err, http, mobile_); return; }
        VComments cm;
        ParseVComments(body, cm);
        for (size_t i = 0; i < cm.items.size(); i++) {
            Row r; r.type = RtComment;
            const VComment& m = cm.items[i];
            r.a = JoinDot(m.author, m.published);
            r.b = m.text;
            r.it.meta = m.likes.empty() || m.likes == "0" || m.likes == " " ? Str() : m.likes + " likes";
            p->rows.push_back(r);
        }
        p->cont = cm.cont;
        if (p->rows.empty()) p->error = "No comments.";
        break; }
    case WqLike:
        Toast(err ? Str("Could not send your like") : watch_.likeStatus > 0 ? Str("Added to Liked videos") :
              watch_.likeStatus < 0 ? Str("Disliked") : Str("Rating removed"));
        break;
    case WqSub:
        if (err) { watch_.subscribed = !watch_.subscribed; Toast("Could not change the subscription"); }
        else Toast(watch_.subscribed > 0 ? "Subscribed" : "Unsubscribed");
        break;
    case WqLater: {
        bool ok = !err && body.find("STATUS_SUCCEEDED") != Str::npos;
        Toast(!ok ? "Watch later could not be changed" : q.arg == "+" ? "Saved to Watch later" : "Removed from Watch later");
        break; }
    case WqTrack:
        if (err || !ParseVTracking(body, track_)) { trackState_ = 9; break; }
        {
            ses_.now = host_.Now();
            static const char abc[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
            cpn_ = "";
            for (int i = 0; i < 16; i++) cpn_ += abc[host_.Random() & 63];
            trackFrom_ = 0;
            Ask(WqPing, VTrackPing(ses_, track_.playback, cpn_, 0, pi_.posMs / 1000, pi_.durMs / 1000, false), q.serial, now_.id, false);
            trackState_ = 2;
        }
        break;
    default: break;
    }
}

// ---------------------------------------------------------------- pages without a network answer
void Ui::BuildSearch(Page& p) {
    p.rows.clear();
    AddRow(p, RtAction, "Search YouTube", "Or just start typing", AcSearchNew, IcSearch);
    if (!recent_.empty()) {
        AddRow(p, RtHeader, "Recent searches", "", 0, -1);
        for (size_t i = 0; i < recent_.size(); i++) AddRow(p, RtAction, recent_[i], "", AcRecent0 + (int)i, IcHistory);
    }
    AddRow(p, RtHeader, "Topics", "", 0, -1);
    AddRow(p, RtAction, "Live channels", "", AcLive, IcPlay);
    for (int i = 0; i < kTopics; i++) AddRow(p, RtAction, kTopicNames[i], "", AcTopic0 + i, IcPlay);
    p.loaded = true;
}

void Ui::BuildYou(Page& p) {
    p.rows.clear();
    if (!SignedIn()) AddRow(p, RtAction, "Sign in", "For your own feed, history and playlists", AcSignin, IcKey);
    AddRow(p, RtAction, "History", SignedIn() ? "" : "Needs sign-in", AcHistory, IcHistory);
    AddRow(p, RtAction, "Watch later", SignedIn() ? "" : "Needs sign-in", AcLater, IcLater);
    AddRow(p, RtAction, "Liked videos", SignedIn() ? "" : "Needs sign-in", AcLiked, IcLike);
    AddRow(p, RtAction, "Playlists", SignedIn() ? "" : "Needs sign-in", AcPlaylists, IcList);
    AddRow(p, RtAction, "Live channels", "TV and other channels that are on now", AcLive, IcPlay);
    AddRow(p, RtHeader, "App", "", 0, -1);
    AddRow(p, RtAction, "Settings", "", AcSettings, IcGear);
    if (SignedIn()) AddRow(p, RtAction, "Sign-in", "Signed in with cookie.txt", AcSignin, IcKey);
    AddRow(p, RtAction, "Shortcut keys", "", AcKeys, IcKey);
    AddRow(p, RtAction, "About KeyTube", "", AcAbout, IcInfo);
    p.loaded = true;
}

void Ui::BuildSettings(Page& p) {
    int sel = p.sel;
    p.rows.clear();
    AddRow(p, RtAction, "Video quality", Num(quality_) + "p", AcQuality, IcHd);
    AddRow(p, RtAction, "Frame rate", rate_ == 0 ? "Automatic: half when the phone is too slow" : rate_ == 1 ? "Full" : "Half: steady, less work for the phone", AcRate, IcPlay);
    if (SignedIn()) AddRow(p, RtAction, "Play with my login", useLogin_ ? "On" : "Off", AcLoginPlay, IcKey);
    AddRow(p, RtAction, "Autoplay next video", autoplay_ ? "On" : "Off", AcAutoplay, IcNext);
    AddRow(p, RtAction, "Connection", mobile_ ? "Wi-Fi, or mobile data when there is no Wi-Fi" : "Wi-Fi only", AcMobile, IcGear);
    AddRow(p, RtAction, "Theme", light_ ? "Light" : "Dark", AcTheme, IcGear);
    AddRow(p, RtAction, "Save watch history to account", history_ ? "On" : "Off", AcHistoryOn, IcHistory);
    Str rn = region_;
    for (int i = 0; i < 4; i++) if (region_ == kRegions[i]) rn = kRegionNames[i];
    AddRow(p, RtAction, "Country for popular videos", rn, AcRegion, IcHome);
    if (!helper_.empty()) AddRow(p, RtAction, "Video helper", helper_.empty() ? Str("Off") : helper_.substr(0, helper_.find('/')), AcHelper, IcDown);
    p.sel = sel < (int)p.rows.size() ? sel : 0;
    p.loaded = true;
}

void Ui::BuildSignin(Page& p) {
    p.rows.clear();
    if (SignedIn()) AddRow(p, RtText, "You are signed in. If your feeds stop working, make a new cookie.txt with the same steps.", "", 0, -1);
    else AddRow(p, RtText, "YouTube often refuses videos without a sign-in. You need a PC once. A second Google account is safer than your main one.", "", 0, -1);
    AddRow(p, RtText, "1. PC: open a private (incognito) window and sign in to youtube.com.", "", 0, -1);
    AddRow(p, RtText, "2. In the same window, export the cookies of youtube.com with a browser add-on that saves a cookies.txt file (\"Netscape format\"). "
                      "Allow the add-on in private windows first.", "", 0, -1);
    AddRow(p, RtText, "3. Close the window. Do not press Sign out, or the file stops working.", "", 0, -1);
    AddRow(p, RtText, "4. Connect the phone by cable and copy the file to:", "", 0, -1);
    AddRow(p, RtText, host_.CookiePath(), "", 0, -1);
    AddRow(p, RtAction, "I have copied it", "Read cookie.txt now", AcReload, IcKey);
    AddRow(p, RtText, "Never send this file to anyone, also not to the maker of KeyTube. Who has it can use your Google account. KeyTube sends it only to youtube.com.", "", 0, -1);
    p.sel = 0;
    p.loaded = true;
}

void Ui::BuildAbout(Page& p) {
    p.rows.clear();
    AddRow(p, RtText, "KeyTube " KT_VERSION, "", 0, -1);
    AddRow(p, RtText, "An unofficial YouTube app for Nokia phones with keys. It is not made or approved by YouTube or Google and can stop "
                      "working when YouTube changes.", "", 0, -1);
    AddRow(p, RtAction, "Shortcut keys", "", AcKeys, IcKey);
    AddRow(p, RtAction, "Licences", "", AcLicences, IcInfo);
    AddRow(p, RtText, "Problems? Send the file keytube_log.txt. It does not contain your sign-in.", "", 0, -1);
    AddRow(p, RtText, "Built on RetroTube and RetroTLS by Manoj Anasuri (MIT), BearSSL by Thomas Pornin (MIT), FFmpeg (LGPL 2.1), QuickJS-ng (MIT), HarfBuzz (MIT), stb (public domain) and Noto Sans Bengali by Google (OFL 1.1).", "", 0, -1);
    p.loaded = true;
}

void Ui::BuildKeys(Page& p) {
    p.rows.clear();
    AddRow(p, RtText, "The number keys work without Fn.", "", 0, -1);
    static const char* const t[] = {
        "#In lists", "1|Home", "2|Subscriptions", "3|You", "4|History", "5|Watch later", "6|Liked videos", "7|Page up", "8|Live channels", "9|Page down",
        "0|Refresh", "*|Video quality", "#|Search", "S|Search", "W|Save to Watch later", "C|Go to channel", "K|This page",
        "#While watching", "OK|Pause or play", "Left, Right|10 seconds", "Up, Down|Details", "5|Full screen, or fill the screen", "4, 6|10 seconds", "1, 3|1 minute",
        "2, 8|Volume", "7|From the start", "9|Next video", "0|Sound only", "*|Video quality", "#|Search", "L|Like", "D|Dislike", "W|Save to Watch later", "C|Comments", "E|Details",
        "X|Frame rate", "K|This page" };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++) {
        Str x = t[i];
        size_t b = x.find('|');
        if (b == Str::npos) AddRow(p, RtHeader, x.substr(1), "", 0, -1);
        else AddRow(p, RtKey, x.substr(b + 1), x.substr(0, b), 0, -1);
    }
    p.loaded = true;
}

void Ui::BuildWatch(Page& p) {
    int sel = p.sel;
    bool had = !p.rows.empty();
    p.rows.clear();
    AddRow(p, RtStrip, "", "", 0, -1);
    Row t; t.type = RtTitle; t.a = now_.title;
    t.b = haveWatch_ ? JoinDot(watch_.shortViews.empty() ? watch_.views : watch_.shortViews, watch_.age.empty() ? watch_.date : watch_.age) : now_.meta;
    t.action = AcDescr;
    p.rows.push_back(t);
    Row ch; ch.type = RtChannel;
    ch.it.kind = VKChannel; ch.it.title = haveWatch_ ? watch_.channel : now_.channel;
    ch.it.id = ch.it.channelId = haveWatch_ ? watch_.channelId : now_.channelId;
    ch.it.meta = watch_.subs; ch.it.thumb = haveWatch_ ? watch_.channelThumb : now_.avatar;
    if (!ch.it.title.empty()) p.rows.push_back(ch);
    if (haveWatch_ && watch_.related.size()) {
        AddRow(p, RtHeader, "Up next", "", 0, -1);
        VFeed f; f.items = watch_.related; f.cont = watch_.relatedCont;
        AddItems(p, f);
    }
    p.sel = had && sel < (int)p.rows.size() ? sel : 0;
    p.loaded = true;
}

// ---------------------------------------------------------------- opening things
void Ui::OpenFeed(int src, const Str& title, const Str& arg, const Str& arg2) {
    bool account = src == SrcHistory || src == SrcLater || src == SrcLiked || src == SrcPlaylists;
    if (account && !SignedIn()) { Do(AcSignin); return; }
    Page* p = Push(PkFeed, title);
    p->src = src; p->arg = arg; p->arg2 = arg2;
    Load(*p, true);
}

void Ui::OpenItem(const VItem& in) {
    VItem it = in;                                         // the row may go away while the page opens
    if (it.kind == VKVideo) OpenVideo(it);
    else if (it.kind == VKPlaylist) OpenFeed(SrcPlaylist, it.title, it.id, "");
    else if (it.kind == VKChannel && !it.channelId.empty()) OpenFeed(SrcChannel, it.title, it.channelId, "");
}

void Ui::OpenVideo(const VItem& in) {
    VItem it = in;
    if (it.upcoming) { Toast("This video has not started yet"); return; }
    Page* p = 0;
    if (!stack_.empty() && stack_.back()->kind == PkWatch) {        // from Up next: same page again
        p = stack_.back();
        StopPlaying();
        DropRequests(p->serial);
        p->rows.clear(); p->sel = 0; p->top = 0; p->strip = 0; p->error = ""; p->cont = ""; p->more = false;
    } else {
        // one film at a time: an older watch page below would start a second one
        for (size_t i = 0; i < stack_.size(); i++) if (stack_[i]->kind == PkWatch) {
            StopPlaying();
            DropRequests(stack_[i]->serial);
            delete stack_[i];
            stack_.erase(stack_.begin() + i);
            break;
        }
        p = Push(PkWatch, "");
    }
    now_ = it;
    watch_ = VWatch(); haveWatch_ = false; full_ = true; zoom_ = false;
    client_ = 0; retryAt_ = 0; sesRetried_ = false; bot_ = helperTried_ = helperDown_ = loginTried_ = false; loginNote_ = ""; liveNow_ = it.live; trackState_ = 0; endedTicks_ = 0;
    track_ = VTracking();
    pi_ = PlayInfo(); pi_.state = PLoading; pi_.durMs = it.live ? 0 : it.durSecs * 1000; pi_.live = it.live;
    BuildWatch(*p);
    AskPlayer();
    // The details (0.9 MB, packed 0.15) wait until some film is stored: together they made the film stop at its start.
    nextWanted_ = true; playTicks_ = barTicks_ = 0;
    p->loading = true;
    dirty_ = true;
}

void Ui::AskDetails() {
    if (!nextWanted_) return;
    nextWanted_ = false;
    for (size_t i = 0; i < stack_.size(); i++) if (stack_[i]->kind == PkWatch) {
        ses_.now = host_.Now();
        stack_[i]->loading = Ask(WqNext, VNextRequest(ses_, now_.id), stack_[i]->serial, now_.id, !full_) > 0;
    }
}

// In the full view without a bar: shows the bar for about 4 seconds
void Ui::WakeBar() { if (P().kind == PkWatch && full_) { barTicks_ = 16; dirty_ = true; } }
int Ui::BarY(int w, int h) const {
    if (!(w > h && zoom_)) return w * 9 / 16;
    return h - 28;
}

// Films need a visitor session, as every browser gets one from YouTube's front page. It is used for
// 6 hours, then a new one is fetched (the way RetroTube does it, tested on a Nokia 808).
int Ui::WatchSerial() const {
    for (size_t i = 0; i < stack_.size(); i++) if (stack_[i]->kind == PkWatch) return stack_[i]->serial;
    return -1;
}
const long kSessionAge = 6 * 3600, kSessionYoung = 10 * 60;
bool Ui::SessionFresh() {
    long age = host_.Now() - playAt_;
    return !play_.visitor.empty() && playAt_ != 0 && age >= 0 && age < kSessionAge;
}
void Ui::AskSession() {
    if (!sesBusy_) sesBusy_ = Ask(WqSession, VSessionRequest(), -1, "", sesWait_) > 0;
}

// Order: VISIONOS, IOS_PRODUCER, ANDROID_VR, as RetroTube.
void Ui::AskPlayer() {
    const Vec<Client>& cl = DefaultClients();
    if (stack_.empty()) return;
    viaHelper_ = viaLogin_ = unlocking_ = false;
    if (!helper_.empty() && !helperTried_) {
        helperTried_ = true;
        size_t sl = helper_.find('/');
        Request r;
        r.url = "http://" + helper_.substr(0, sl) + "/video?k=" + helper_.substr(sl + 1) + "&id=" + now_.id;
        playUa_ = "KeyTube";
        viaHelper_ = playerAsked_ = Ask(WqPlayer, r, WatchSerial(), now_.id, true) > 0;
        if (viaHelper_) return;
    }
    if (SignedIn() && useLogin_ && !loginTried_) {            // the user's own login first
        if ((sts_.empty() || !SessionFresh()) && !sesWait_) {   // its request must name YouTube's current player
            sesWait_ = playerAsked_ = true;
            AskSession();
            if (sesBusy_) return;
            sesWait_ = false;
        }
        loginTried_ = true;
        ses_.now = host_.Now();
        playUa_ = kTvUa;
        viaLogin_ = playerAsked_ = Ask(WqPlayer, VLoginPlayerRequest(ses_, now_.id, sts_), WatchSerial(), now_.id, true) > 0;
        if (viaLogin_) return;
    }
    if (client_ >= (int)cl.size()) {
        long age = host_.Now() - playAt_;
        if (bot_ && !sesRetried_ && (age < 0 || age > kSessionYoung)) {      // an old session: once more with a new one
            sesRetried_ = true;
            client_ = 0;
            play_.visitor = ""; playAt_ = 0;
        } else {
            pi_.state = PError;
            if (helperDown_) pi_.text = "The helper did not answer. Is it running on your PC, and is the phone on the same Wi-Fi?";
            else if (!loginNote_.empty()) pi_.text = loginNote_;
            else if (bot_) pi_.text = !SignedIn() ? "YouTube wants a login for this video. Sign in first: You > Sign-in." : "YouTube refused this video. Turn on Settings > Play with my login.";
            else if (pi_.text.empty()) pi_.text = "This video cannot be played here.";
            return;
        }
    }
    if (!SessionFresh() && !sesWait_) {
        sesWait_ = true;
        playerAsked_ = true;
        AskSession();
        if (sesBusy_) return;
        sesWait_ = false;
    }
    const Client& c = cl[client_];
    playUa_ = c.ua;
    playerAsked_ = Ask(WqPlayer, VPlayerRequest(play_, c, now_.id), WatchSerial(), now_.id, true) > 0;
    if (!playerAsked_) { pi_.state = PError; pi_.text = "The network could not be started."; }
}

void Ui::NextClient(const Str& why) {
    const Vec<Client>& cl = DefaultClients();
    if (viaHelper_) { pi_.state = PError; pi_.text = "Helper: " + why; return; }
    if (viaLogin_) {
        // kept short: it is shown on the player page, so a photo of the phone is enough to see what happened
        loginNote_ = "Login test: " + (loginNote_.empty() ? why : loginNote_ + " " + why);
        host_.Log("film: " + loginNote_);
        AskPlayer();
        return;
    }
    host_.Log("film: " + (client_ < (int)cl.size() ? cl[client_].name : Str("?")) + " refused: " + why);
    pi_.text = why;
    client_++;
    AskPlayer();
}

// the n value in a film address, "&n=..." or (in a live list's address) "/n/.../"
static size_t NAt(const Str& u) {
    size_t p = u.find("&n="); if (p == Str::npos) p = u.find("?n=");
    if (p == Str::npos) p = u.find("/n/");
    return p == Str::npos ? p : p + 3;
}
static size_t NEnd(const Str& u, size_t p) { while (p < u.size() && u[p] != '&' && u[p] != '/') p++; return p; }
static Str UrlN(const Str& u) { size_t p = NAt(u); return p == Str::npos ? Str() : u.substr(p, NEnd(u, p) - p); }
static void SetUrlN(Str& u, const Str& n) {
    size_t p = NAt(u);
    if (p == Str::npos || n.empty()) return;
    u = u.substr(0, p) + UrlEncode(n) + u.substr(NEnd(u, p));
}

void Ui::GotPlayer(const Str& body) {
    VPlayer pl;
    if (!ParseVPlayer(body, pl) && !viaHelper_) { NextClient("The answer could not be read."); return; }
    int avc = 0, aac = 0, noUrl = 0, cip = 0, np = 0, pieces = 0;
    for (size_t i = 0; i < pl.formats.size(); i++) {
        VFormat& f = pl.formats[i];
        if (f.cipher) { cip++; if (!viaLogin_) f.url = ""; }     // only solved for the player that was asked with a login
        if (!UrlN(f.url).empty()) np++;
        if (f.targetSecs) pieces++;
        if (f.url.empty()) noUrl++;
        else if (f.isAvc()) avc++;
        else if (f.isAac()) aac++;
    }
    host_.Log("film: " + (viaHelper_ ? Str("helper") : viaLogin_ ? Str("login") : DefaultClients()[client_].name) + " says " + pl.status + ", " + Num((long)pl.formats.size()) + " formats (H.264 " +
              Num(avc) + ", AAC " + Num(aac) + ", without address " + Num(noUrl) + ", locked " + Num(cip) + ", n " + Num(np) + ")" + (pl.live ? ", live: pieces " + Num(pieces) + ", list " + Num(pl.hls.empty() ? 0 : 1) : Str()) +
              ", session " + (play_.visitor.empty() ? Str("none") : Num((host_.Now() - playAt_) / 60) + " min old"));
    if (pieces && pl.status == "OK") pl.live = true;
    if (viaLogin_) loginNote_ = pl.status + ", f" + Num((long)pl.formats.size()) + " v" + Num(avc) + " a" + Num(aac) + " k" + Num(cip) + " n" + Num(np) + (pl.live ? " p" + Num(pieces) + " h" + Num(pl.hls.empty() ? 0 : 1) : Str()) + ".";
    if (pl.status == "LOGIN_REQUIRED" && pl.reason.find("bot") != Str::npos) bot_ = true;
    VFormat v, a;
    bool ok = pl.status == "OK", picked = ok && PickStreams(pl, quality_, 30, v, a);
    if (pl.live) {
        if (!picked || !v.targetSecs || !a.targetSecs) { v = a = VFormat(); picked = !pl.hls.empty(); }     // then only the list
    }
    if (!ok || !picked) {
        if (viaHelper_) { pi_.state = PError; pi_.text = "Helper: " + (pl.reason.empty() ? Str("no fitting video format.") : pl.reason); return; }
        NextClient(pl.reason.empty() ? Str(pl.live ? "No live stream in the answer." : "No picture format this phone can play.") : pl.reason);
        return;
    }
    if (now_.title.empty()) now_.title = pl.title;
    if (now_.channel.empty()) now_.channel = pl.author;
    if (pl.live) { pi_.durMs = 0; pi_.live = true; }
    else if (pl.lengthSecs) pi_.durMs = (int)pl.lengthSecs * 1000;
    pi_.text = "";
    liveNow_ = pl.live;
    unHls_ = pl.live ? pl.hls : Str();
    unWhat_.clear();
    Vec<Str> in;
    if (viaLogin_) {                                         // the links only work with the puzzles solved
        Str n[3]; n[0] = UrlN(v.url); n[1] = UrlN(a.url); n[2] = UrlN(unHls_);
        for (int i = 0; i < 3; i++) if (!n[i].empty() && in.size() < 4) { in.push_back(n[i]); unWhat_.push_back(i); }
        if (!v.sig.empty() || !a.sig.empty()) {
            if (in.size() > 2) { in.pop_back(); unWhat_.pop_back(); unHls_ = ""; }                         // four at a time
            if (!v.sig.empty()) { in.push_back("s:" + v.sig); unWhat_.push_back(3); }
            if (!a.sig.empty()) { in.push_back("s:" + a.sig); unWhat_.push_back(4); }
        }
    }
    if (in.size()) {
        if (playerId_.empty()) { NextClient("The player name is missing."); return; }
        unV_ = v; unA_ = a; unlocking_ = true;
        host_.Unlock(playerId_, in);
        return;
    }
    PlayNow(v, a);
}

void Ui::PlayNow(const VFormat& v, const VFormat& a) {
    if (liveNow_) host_.PlayLive(v, a, unHls_, playUa_, quality_);
    else host_.Play(v, a, playUa_, retryAt_);
}

void Ui::PollUnlock() {
    Vec<Str> o; Str t;
    int r = host_.UnlockState(o, t);
    if (r == 0) { pi_.text = t; return; }
    unlocking_ = false;
    pi_.text = "";
    if (r < 0) { NextClient(t); return; }
    for (size_t i = 0; i < o.size() && i < unWhat_.size(); i++) switch (unWhat_[i]) {
        case 0: SetUrlN(unV_.url, o[i]); break;
        case 1: SetUrlN(unA_.url, o[i]); break;
        case 2: SetUrlN(unHls_, o[i]); break;
        case 3: unV_.url += "&" + unV_.sigName + "=" + UrlEncode(o[i]); break;
        case 4: unA_.url += "&" + unA_.sigName + "=" + UrlEncode(o[i]); break;
    }
    loginNote_ += " Puzzle solved.";
    PlayNow(unV_, unA_);
}

void Ui::StopPlaying() {
    // tell YouTube how far the video was watched, so "continue watching" is right
    if (trackState_ == 2 && !track_.watchtime.empty() && pi_.posMs > 0 && !pi_.live) {
        ses_.now = host_.Now();
        Ask(WqPing2, VTrackPing(ses_, track_.watchtime, cpn_, trackFrom_, pi_.posMs / 1000, pi_.durMs / 1000, true), -1, "", false);
    }
    trackState_ = 0;
    unlocking_ = false;
    host_.Stop();
    pi_ = PlayInfo();
}

void Ui::PlayNext(bool automatic) {
    for (size_t i = 0; i < watch_.related.size(); i++) {
        const VItem& it = watch_.related[i];
        if (it.kind == VKVideo && !it.live && !it.upcoming && it.id != now_.id) {
            VItem next = it;
            bool details = !full_;
            OpenVideo(next);
            if (automatic) full_ = !details;
            return;
        }
    }
    AskDetails();
    Toast("No next video yet");
}

void Ui::Track() {
    if (!SignedIn() || !history_ || stack_.empty()) return;
    if (trackState_ == 0 && pi_.state == PPlaying && pi_.posMs > 5000) {
        trackState_ = 1;
        ses_.now = host_.Now();
        if (!Ask(WqTrack, VTrackingRequest(ses_, now_.id), P().serial, now_.id, false)) trackState_ = 9;
    }
}

void Ui::Search(const Str& q) {
    if (q.empty()) return;
    for (size_t i = 0; i < recent_.size(); i++) if (recent_[i] == q) { recent_.erase(recent_.begin() + i); break; }
    Vec<Str> r; r.push_back(q);
    for (size_t i = 0; i < recent_.size() && i < 5; i++) r.push_back(recent_[i]);
    recent_ = r;
    Save();
    BuildSearch(tabs_[TabSearch]);
    OpenFeed(SrcSearch, q, q, "");
}

void Ui::TextEntered(bool ok, const Str& text) {
    int f = askFor_; askFor_ = AskNone;
    dirty_ = true;
    if (!ok) return;
    if (f == AskHelper) {
        // "192.168.0.5/123456", with or without http:// and the port
        Str t;
        for (size_t i = 0; i < text.size(); i++) if (text[i] > ' ') t += text[i];
        if (t.size() > 7 && t.substr(0, 7) == "http://") t = t.substr(7);
        size_t sl = t.find('/');
        bool good = sl != Str::npos && sl >= 7 && t.size() - sl == 7;
        int dots = 0;
        for (size_t i = 0; i < t.size(); i++) {
            char ch = t[i];
            if (ch == '.' && i < sl) dots++;
            else if (ch == ':' && i < sl) ;
            else if (i != sl && (ch < '0' || ch > '9')) good = false;
        }
        if (t.empty()) { helper_ = ""; Toast("Helper is off"); }
        else if (!good || dots != 3) { Toast("Type it like 192.168.0.5/123456"); return; }
        else {
            if (t.find(':') == Str::npos) t = t.substr(0, sl) + ":8099" + t.substr(sl);
            helper_ = t;
            Toast("Helper is on");
        }
        Save();
        if (P().kind == PkSettings) BuildSettings(P());
        return;
    }
    if (f != AskSearch) return;
    size_t a = 0, b = text.size();
    while (a < b && text[a] == ' ') a++;
    while (b > a && text[b - 1] == ' ') b--;
    Str q = text.substr(a, b - a);
    // a pasted YouTube address opens that video
    size_t p = q.find("v=");
    if (q.find("youtube.com/") != Str::npos && p != Str::npos && q.size() >= p + 13) { VItem it; it.kind = VKVideo; it.id = q.substr(p + 2, 11); OpenVideo(it); return; }
    p = q.find("youtu.be/");
    if (p != Str::npos && q.size() >= p + 20) { VItem it; it.kind = VKVideo; it.id = q.substr(p + 9, 11); OpenVideo(it); return; }
    Search(q);
}

// ---------------------------------------------------------------- actions
void Ui::AddMenu(const Str& t, int action, const char* key) { MenuItem m; m.text = t; m.action = action; m.key = key; menu_.push_back(m); }
void Ui::PickMenu(const Str& title) { menu_.clear(); menuSel_ = 0; menuTitle_ = title; menuOn_ = true; dirty_ = true; }

void Ui::OpenMenu() {
    PickMenu("");
    Page& p = P();
    const Row* r = p.sel >= 0 && p.sel < (int)p.rows.size() ? &p.rows[p.sel] : 0;
    bool onVideo = r && r->type == RtVideo && !(p.kind == PkWatch && full_);
    if (p.kind == PkWatch && full_) {
        AddMenu("Search", AcSearchNew, "#");
        AddMenu(zoom_ ? "Fit to screen" : "Fill the screen", AcZoom, "5");
        AddMenu(sound_ ? "Show the picture" : "Sound only", AcSound, "0");
        AddMenu("Video quality " + Num(quality_) + "p", AcQuality, "*");
        AddMenu("Frame rate", AcRate, "X");
        AddMenu("Details", AcDetails, "E");
        AddMenu("Next video", AcNextVideo, "9");
        if (!pi_.live) AddMenu("Play from the start", AcRestart, "7");
        if (SignedIn()) AddMenu("Save to Watch later", AcAddLater, "W");
    } else {
        if (onVideo) {
            if (p.kind != PkWatch) AddMenu("Play", AcOpen, "OK");
            if (SignedIn()) AddMenu(p.src == SrcLater ? "Remove from Watch later" : "Save to Watch later", p.src == SrcLater ? AcRemoveLater : AcAddLater, "W");
            if (!r->it.channelId.empty() && p.src != SrcChannel) AddMenu("Go to channel", AcGoChannel, p.kind == PkWatch ? "" : "C");
        }
        if (p.kind == PkWatch) {
            AddMenu("Full screen", AcFull, "5");
            AddMenu(sound_ ? "Show the picture" : "Sound only", AcSound, "0");
        }
        AddMenu("Search", AcSearchNew, "#");
        if (p.src == SrcSearch) AddMenu("Filter results", AcFilter, "");
        if (p.kind == PkFeed && p.src != SrcNone) AddMenu("Refresh", AcRefresh, "0");
        if (p.kind == PkSearch && !recent_.empty()) AddMenu("Clear recent searches", AcClearRecent, "");
        if (p.kind != PkWatch && p.src != SrcLive) AddMenu("Live channels", AcLive, "8");
        AddMenu("Video quality " + Num(quality_) + "p", AcQuality, "*");
    }
    if (p.kind != PkSettings) AddMenu("Settings", AcSettings, "");
    AddMenu("Shortcut keys", AcKeys, "K");
    AddMenu("Exit", AcExit, "");
}

void Ui::Do(int a) {
    Page& p = P();
    dirty_ = true;
    if (a >= AcRecent0 && a < AcRecent0 + (int)recent_.size()) { Str q = recent_[a - AcRecent0]; Search(q); return; }
    if (a >= AcTopic0 && a < AcTopic0 + kTopics) { OpenFeed(SrcPopular, kTopicNames[a - AcTopic0], kTopicQuery[a - AcTopic0], ""); return; }
    if (a >= AcFilter0 && a < AcFilter0 + kFilters) { p.arg2 = kFilterKeys[a - AcFilter0]; Load(p, true); return; }
    if (a >= AcRate0 && a < AcRate0 + 3) {
        rate_ = a - AcRate0; Save();
        host_.FrameRate(rate_);
        if (p.kind == PkSettings) BuildSettings(p);
        else Toast(Str("Frame rate: ") + kRateNames[rate_]);
        return;
    }
    if (a >= AcRegion0 && a < AcRegion0 + 4) {
        region_ = kRegions[a - AcRegion0]; SetVRegion(region_.c_str()); Save();
        if (p.kind == PkSettings) BuildSettings(p);
        tabs_[TabHome].loaded = false;
        return;
    }
    if (a >= AcQuality0 && a < AcQuality0 + 3) {
        int q = kQuality[a - AcQuality0];
        if (q == quality_) return;
        quality_ = q; Save();
        if (p.kind == PkSettings) BuildSettings(p);
        if (p.kind == PkWatch) {                             // carry on at the same place
            retryAt_ = pi_.posMs; client_ = 0; helperTried_ = helperDown_ = loginTried_ = false; loginNote_ = "";
            host_.Stop();
            pi_.state = PLoading;
            AskPlayer();
        }
        return;
    }
    switch (a) {
    case AcRefresh: Load(p, true); break;
    case AcExit: StopPlaying(); host_.Exit(); break;
    case AcSettings: BuildSettings(*Push(PkSettings, "Settings")); break;
    case AcSignin: BuildSignin(*Push(PkText, "Sign in")); break;
    case AcKeys: if (p.kind != PkText || !(p.title == "Shortcut keys")) BuildKeys(*Push(PkText, "Shortcut keys")); break;
    case AcLive: {
        int k = 0;
        for (int i = 0; i < 4; i++) if (region_ == kRegions[i]) k = i;
        OpenFeed(SrcLive, "Live channels", kLiveQuery[k], "");
        break; }
    case AcSound:
        sound_ = !sound_;
        host_.SoundOnly(sound_);
        Toast(sound_ ? "Sound only" : "Picture on");
        break;
    case AcRate: PickMenu("Frame rate"); for (int i = 0; i < 3; i++) { AddMenu(Str(kRateNames[i]) + (i == 0 ? ": half when needed" : i == 2 ? ": steady" : ""), AcRate0 + i); if (rate_ == i) menuSel_ = i; } break;
    case AcAbout: BuildAbout(*Push(PkText, "About")); break;
    case AcHistory: OpenFeed(SrcHistory, "History", "", ""); break;
    case AcLater: OpenFeed(SrcLater, "Watch later", "", ""); break;
    case AcLiked: OpenFeed(SrcLiked, "Liked videos", "", ""); break;
    case AcPlaylists: OpenFeed(SrcPlaylists, "Playlists", "", ""); break;
    case AcOpen: Activate(p); break;
    case AcSearchNew: askFor_ = AskSearch; host_.AskText("Search YouTube", p.src == SrcSearch ? p.arg : Str()); break;
    case AcClearRecent: recent_.clear(); Save(); BuildSearch(tabs_[TabSearch]); tabs_[TabSearch].sel = 0; break;
    case AcGoChannel: if (p.sel < (int)p.rows.size()) { VItem it = p.rows[p.sel].it; OpenFeed(SrcChannel, it.channel, it.channelId, ""); } break;
    case AcAddLater: case AcRemoveLater: {
        bool strip = p.kind == PkWatch && (full_ || p.sel >= (int)p.rows.size() || p.rows[p.sel].type != RtVideo);
        if (!SignedIn()) { Toast("Sign in first (You > Sign in)"); break; }
        if (!strip && (p.sel >= (int)p.rows.size() || p.rows[p.sel].type != RtVideo)) break;
        Str id = strip ? now_.id : p.rows[p.sel].it.id;
        ses_.now = host_.Now();
        Ask(WqLater, VWatchLaterEdit(ses_, id, a == AcAddLater), -1, a == AcAddLater ? "+" : "-", true);
        if (a == AcRemoveLater) { p.rows.erase(p.rows.begin() + p.sel); if (p.sel && p.sel >= (int)p.rows.size()) p.sel--; }
        break; }
    case AcLike: case AcDislike: {
        if (!SignedIn()) { Toast("Sign in first (You > Sign in)"); break; }
        int want = a == AcLike ? 1 : -1;
        watch_.likeStatus = watch_.likeStatus == want ? 0 : want;
        ses_.now = host_.Now();
        Ask(WqLike, VLikeRequest(ses_, now_.id, watch_.likeStatus), -1, "", true);
        break; }
    case AcSubscribe:
        if (!SignedIn()) { Toast("Sign in first (You > Sign in)"); break; }
        if (watch_.channelId.empty()) break;
        watch_.subscribed = watch_.subscribed > 0 ? 0 : 1;
        ses_.now = host_.Now();
        Ask(WqSub, VSubscribeRequest(ses_, watch_.channelId, watch_.subscribed > 0), -1, "", true);
        break;
    case AcComments: {
        if (watch_.commentsCont.empty()) { Toast(haveWatch_ ? "Comments are turned off" : "Still loading"); break; }
        Str tok = watch_.commentsCont;
        Page* n = Push(PkComments, "Comments");
        n->cont = tok; LoadMore(*n); n->loading = n->more; n->more = false;
        break; }
    case AcDescr: {
        if (!haveWatch_) break;
        Page* n = Push(PkText, "Description");
        // cut into blocks so the keys can move through it
        Str d = watch_.description;
        Str head = JoinDot(watch_.views, watch_.date);
        AddRow(*n, RtText, now_.title + (head.empty() ? "" : "\n") + head, "", 0, -1);
        while (!d.empty()) {
            size_t e = d.size() <= 200 ? d.size() : d.find('\n', 120);
            if (e == Str::npos || e > 420) { e = d.size() < 300 ? d.size() : d.find(' ', 260); if (e == Str::npos) e = d.size(); }
            Str part = d.substr(0, e);
            if (!part.empty()) AddRow(*n, RtText, part, "", 0, -1);
            d = e + 1 < d.size() ? d.substr(e + 1) : Str();
        }
        break; }
    case AcQuality: PickMenu("Video quality"); for (int i = 0; i < 3; i++) { AddMenu(Num(kQuality[i]) + "p" + (i == 0 ? "  smoothest" : i == 2 ? "  may be slow" : ""), AcQuality0 + i); if (kQuality[i] == quality_) menuSel_ = i; } break;
    case AcRegion: PickMenu("Country"); for (int i = 0; i < 4; i++) { AddMenu(kRegionNames[i], AcRegion0 + i); if (region_ == kRegions[i]) menuSel_ = i; } break;
    case AcFilter: PickMenu("Filter results"); for (int i = 0; i < kFilters; i++) { AddMenu(kFilterNames[i], AcFilter0 + i); if (p.arg2 == kFilterKeys[i]) menuSel_ = i; } break;
    case AcLoginPlay: useLogin_ = !useLogin_; Save(); BuildSettings(P()); break;
    case AcHelper: askFor_ = AskHelper; host_.AskText("Address/code from the PC (empty: off)", helper_); break;
    case AcMobile:
        mobile_ = !mobile_; Save(); BuildSettings(p);
        host_.MobileData(mobile_);
        Toast(mobile_ ? "Mobile data allowed. Video uses a lot of it." : "Wi-Fi only");
        break;
    case AcLicences: {
        const int n = sizeof kLicences / sizeof kLicences[0];
        if (p.title == "Licences") {
            if (p.sel < 1 || p.sel > n) break;
            const Licence& l = kLicences[p.sel - 1];
            Page* q = Push(PkText, l.name);
            for (const char* a = l.text; *a;) { const char* e = strchr(a, '\n'); AddRow(*q, RtText, Str(a, e - a), "", 0, -1); a = e + 1; }
            q->loaded = true;
            break;
        }
        Page* q = Push(PkText, "Licences");
        AddRow(*q, RtText, "KeyTube is free and contains these works. FFmpeg is under the LGPL: the source code of KeyTube is free on request, from the place where you got the app, so you can build it with your own FFmpeg.", "", 0, -1);
        for (int i = 0; i < n; i++) AddRow(*q, RtAction, kLicences[i].name, kLicences[i].note, AcLicences, IcInfo);
        q->loaded = true;
        break; }
    case AcAutoplay: autoplay_ = !autoplay_; Save(); BuildSettings(p); break;
    case AcTheme: light_ = !light_; T = light_ ? &kLight : &kDark; Save(); BuildSettings(p); break;
    case AcHistoryOn: history_ = !history_; Save(); BuildSettings(p); break;
    case AcReload: {
        Str c = host_.ReadCookie();
        if (c.empty()) {
            Page* q = Push(PkText, "Not signed in");
            if (host_.CookieState() == 1) {
                AddRow(*q, RtText, "The file was found, but there is no YouTube sign-in in it.", "", 0, -1);
                AddRow(*q, RtText, "Check that you were signed in to youtube.com in that window, and that you exported while the youtube.com page was open. Then make the file again.", "", 0, -1);
            } else {
                AddRow(*q, RtText, "No file was found. Copy it to exactly this place:", "", 0, -1);
                AddRow(*q, RtText, host_.CookiePath(), "", 0, -1);
                AddRow(*q, RtText, "Make the folders if they are not there. The name cookies.txt is fine too.", "", 0, -1);
            }
            q->loaded = true;
            break;
        }
        ses_.cookie = c; ses_.visitor = "";
        BuildYou(tabs_[TabYou]);
        tabs_[TabHome].src = SrcHome; tabs_[TabHome].loaded = false;
        tabs_[TabSubs].rows.clear(); tabs_[TabSubs].loaded = false; tabs_[TabSubs].sel = 0;
        while (!stack_.empty()) Pop();
        tab_ = TabHome;
        Load(tabs_[TabHome], true);
        Toast("Signed in");
        break; }
    case AcFull: full_ = true; break;
    case AcDetails: full_ = false; break;
    case AcNextVideo: PlayNext(false); break;
    case AcZoom: zoom_ = !zoom_; break;
    case AcRestart: if (!pi_.live) host_.Seek(0); break;
    default: break;
    }
}

static const int kStrip[] = { AcFull, AcLike, AcDislike, AcAddLater, AcSubscribe, AcComments, AcNextVideo };
const int kStripN = sizeof(kStrip) / sizeof(kStrip[0]);

void Ui::Activate(Page& p) {
    if (!p.error.empty() && (p.rows.empty() || p.kind == PkComments)) { if (p.kind != PkComments) Load(p, true); return; }
    if (p.sel < 0 || p.sel >= (int)p.rows.size()) return;
    Row& r = p.rows[p.sel];
    if (r.type <= RtChannel) OpenItem(r.it);
    else if (r.type == RtStrip) Do(kStrip[p.strip]);
    else if (r.action) Do(r.action);
}

// ---------------------------------------------------------------- keys
void Ui::Move(int dir) {
    Page& p = P();
    int n = (int)p.rows.size();
    if (!n) return;
    // long texts scroll before the selection moves on
    if (p.sel < n) {
        const Row& r = p.rows[p.sel];
        int y = 0;
        for (int i = 0; i < p.sel; i++) y += p.rows[i].h;
        if (dir > 0 && y + r.h > p.top + listH_ && r.h > listH_) { p.top += listH_ * 2 / 3; return; }
        if (dir < 0 && y < p.top && r.h > listH_) { p.top -= listH_ * 2 / 3; if (p.top < y) p.top = y; return; }
    }
    int s = p.sel;
    do { s += dir; } while (s >= 0 && s < n && p.rows[s].type == RtHeader);
    if (s < 0) { p.top = 0; return; }
    if (s >= n) {
        LoadMore(p);
        if (p.kind == PkFeed || p.kind == PkWatch || p.kind == PkComments) Toast(p.more || p.loading ? "Loading more" : "End of the list");
        return;
    }
    p.sel = s;
    if (s >= n - 4) LoadMore(p);
}

bool Ui::Playing() const { return pi_.state == PPlaying || pi_.state == PBuffering || pi_.state == PPaused || pi_.state == PEnded; }

void Ui::MoreTime(int d) {
    if (!Playing()) return;
    if (pi_.live) { Toast("A live channel cannot be moved"); return; }
    int to = pi_.posMs + d;
    if (to < 0) to = 0;
    if (d > 0 && to > pi_.durMs - 1000) { if (pi_.posMs + 10000 >= pi_.durMs) return; to = pi_.durMs - 5000; if (to < pi_.posMs) return; }
    host_.Seek(to);
    pi_.posMs = to;                                         // so quick presses add up
}

void Ui::PlayerKey(int key, unsigned ch) {
    switch (key) {
    case KOk: case KPlayPause:
        if (pi_.state == PError || (pi_.state == PEnded && pi_.live)) {
            retryAt_ = pi_.live ? 0 : pi_.posMs; host_.Stop(); pi_.state = PLoading; pi_.text = ""; client_ = 0; bot_ = helperTried_ = helperDown_ = loginTried_ = false; loginNote_ = ""; sesRetried_ = false; AskPlayer();
        }
        else if (pi_.state == PEnded) host_.Seek(0);
        else if (Playing()) host_.Pause(pi_.state != PPaused);
        break;
    case KLeft: MoreTime(-10000); break;
    case KRight: MoreTime(10000); break;
    case KUp: case KDown: full_ = false; break;
    case KChar: Hotkey(ch); break;
    default: break;
    }
}

// One key, one action. The same keys on the player and in the lists as far as it makes sense.
void Ui::Hotkey(unsigned raw) {
    unsigned ch = Digit(raw);
    Page& p = P();
    if (ch == '*') { Do(AcQuality); return; }
    if (ch == '#' || ch == 's') { Do(AcSearchNew); return; }
    if (ch == 'k') { Do(AcKeys); return; }
    if (p.kind == PkWatch) {
        switch (ch) {
        case '5': case 'z': if (!full_) full_ = true; else zoom_ = !zoom_; break;
        case '4': MoreTime(-10000); break;
        case '6': MoreTime(10000); break;
        case '1': MoreTime(-60000); break;
        case '3': MoreTime(60000); break;
        case '2': KeyPress(KVolUp, 0); break;
        case '8': KeyPress(KVolDown, 0); break;
        case '7': if (Playing()) Do(AcRestart); break;
        case '9': PlayNext(false); break;
        case '0': case 'a': Do(AcSound); break;
        case 'l': Do(AcLike); if (SignedIn()) Toast(watch_.likeStatus > 0 ? "Liked" : "Like removed"); break;
        case 'd': Do(AcDislike); if (SignedIn()) Toast(watch_.likeStatus < 0 ? "Disliked" : "Dislike removed"); break;
        case 'w': Do(AcAddLater); break;
        case 'c': Do(AcComments); break;
        case 'e': full_ = !full_; break;
        case 'q': Do(AcQuality); break;
        case 'x': Do(AcRate); break;
        case 'p': case ' ': PlayerKey(KOk, 0); break;
        default: break;
        }
        return;
    }
    const Row* r = p.sel >= 0 && p.sel < (int)p.rows.size() ? &p.rows[p.sel] : 0;
    bool video = r && r->type == RtVideo;
    switch (ch) {
    case '1': case '2': case '3':
        while (!stack_.empty()) Pop();
        SwitchTab(ch == '1' ? TabHome : ch == '2' ? TabSubs : TabYou);
        break;
    case '4': if (p.src != SrcHistory) Do(AcHistory); break;
    case '5': if (p.src != SrcLater) Do(AcLater); break;
    case '6': if (p.src != SrcLiked) Do(AcLiked); break;
    case '8': if (p.src != SrcLive) Do(AcLive); break;
    case '7': case '9': for (int i = 0; i < 4; i++) Move(ch == '7' ? -1 : 1); break;
    case '0': if (p.src != SrcNone) Do(AcRefresh); break;
    case 'q': Do(AcQuality); break;
    case 'x': Do(AcRate); break;
    case 'w': if (video) Do(p.src == SrcLater ? AcRemoveLater : AcAddLater); break;
    case 'c': if (video && !r->it.channelId.empty() && p.src != SrcChannel) Do(AcGoChannel); break;
    default: break;
    }
}

void Ui::KeyPress(int key, unsigned ch) {
    dirty_ = true;
    WakeBar();
    if (key == KVolUp || key == KVolDown) {
        host_.Volume(key == KVolUp ? 1 : -1);
        Toast("Volume " + Num(host_.VolumeNow()));
        return;
    }
    if (menuOn_) {
        int n = (int)menu_.size();
        if (key == KUp) menuSel_ = (menuSel_ + n - 1) % n;
        else if (key == KDown) menuSel_ = (menuSel_ + 1) % n;
        else if (key == KBack) menuOn_ = false;
        else if (key == KOk || key == KMenu) { int a = menu_[menuSel_].action; menuOn_ = false; Do(a); }
        else if (key == KChar) {                             // its shortcut, else its place in the menu
            unsigned d = Digit(ch);
            for (int i = 0; i < n; i++) if (menu_[i].key.size() == 1 && (unsigned)(menu_[i].key[0] | (menu_[i].key[0] >= 'A' ? 32 : 0)) == d) { int a = menu_[i].action; menuOn_ = false; Do(a); return; }
            bool plain = true;
            for (int i = 0; i < n; i++) if (!menu_[i].key.empty()) plain = false;
            if (plain && d >= '1' && d <= '9' && d < '1' + (unsigned)n) { int a = menu_[d - '1'].action; menuOn_ = false; Do(a); }
        }
        return;
    }
    if (key == KMenu) { OpenMenu(); return; }
    Page& p = P();
    bool watch = p.kind == PkWatch;
    if (key == KNext) { if (watch) PlayNext(false); return; }
    if (key == KPlayPause) { PlayerKey(key, ch); return; }
    if (key == KBack) {
        if (watch && !full_) { full_ = true; return; }
        if (!stack_.empty()) { Pop(); return; }
        if (tab_ != TabHome) { SwitchTab(TabHome); return; }
        PickMenu("Close KeyTube?"); AddMenu("Close", AcExit); AddMenu("Keep open", AcNone);
        return;
    }
    if (watch && full_) { PlayerKey(key, ch); return; }
    switch (key) {
    case KUp:
        if (watch && p.sel == 0) { full_ = true; break; }
        Move(-1); break;
    case KDown: Move(1); break;
    case KLeft: case KRight: {
        int d = key == KLeft ? -1 : 1;
        if (watch) {
            if (p.sel < (int)p.rows.size() && p.rows[p.sel].type == RtStrip) p.strip = (p.strip + d + kStripN) % kStripN;
            else { for (int i = 0; i < 3; i++) Move(d); }
        } else if (stack_.empty()) SwitchTab(tab_ + d);
        else for (int i = 0; i < 3; i++) Move(d);
        break; }
    case KOk: Activate(p); break;
    case KChar: Hotkey(ch); break;
    default: break;
    }
}

bool Ui::Tick() {
    ticks_++;
    int was = pi_.state;
    if (toastTicks_ > 0 && !--toastTicks_) { toast_ = ""; dirty_ = true; }
    Page& p = P();
    if (barTicks_ > 0 && pi_.state != PPaused && pi_.state != PBuffering && pi_.state != PLoading && !menuOn_ && !--barTicks_) dirty_ = true;
    if (nextWanted_) {
        if (pi_.state == PPlaying) playTicks_++;
        if (!full_ || p.kind != PkWatch || pi_.bufMs - pi_.posMs > 9000 || playTicks_ > 32 || pi_.state == PError || pi_.state == PEnded) AskDetails();
    }
    // moving dots, but not while they are out of sight behind the film: each full drawing costs the film time
    if ((p.loading || p.more) && !(ticks_ & 1) && !(p.kind == PkWatch && full_)) dirty_ = true;
    bool watching = false;
    for (size_t i = 0; i < stack_.size(); i++) if (stack_[i]->kind == PkWatch) watching = true;
    if (watching && pi_.state != PLoading && pi_.state != PError) {
        PlayInfo n;
        host_.GetPlay(n);
        if (n.state != PNone) {
            if (!n.durMs) n.durMs = pi_.durMs;
            if (n.state == PError && pi_.state != PError && client_ < 3 && n.err == 403) {
                retryAt_ = n.posMs; host_.Stop(); pi_.state = PLoading; NextClient(n.text); dirty_ = true; return true;
            }
            if (n.state != pi_.state || n.w != pi_.w || n.h != pi_.h || n.durMs != pi_.durMs) dirty_ = true;
            else if (n.posMs / 1000 != pi_.posMs / 1000) {
                if (p.kind == PkWatch && !menuOn_ && toast_.empty() && n.state == PPlaying) timeDirty_ = true;
                else if (p.kind == PkWatch) dirty_ = true;
            }
            bool ended = n.state == PEnded && pi_.state != PEnded;
            pi_ = n;
            if (ended) endedTicks_ = 16;
        }
        if (pi_.state == PEnded && !pi_.live && autoplay_ && p.kind == PkWatch && endedTicks_ > 0 && !menuOn_) {
            dirty_ = true;
            if (!--endedTicks_) PlayNext(true);
        }
        Track();
    } else if (watching && pi_.state == PLoading) {
        if (!(ticks_ & 1)) dirty_ = true;
        if (unlocking_) PollUnlock();
        else if (!playerAsked_) {
            PlayInfo n;
            host_.GetPlay(n);
            if (n.state == PError && n.err == 403 && client_ < 3) { host_.Stop(); NextClient(n.text); }
            else if (n.state != PNone && n.state != PLoading) { if (!n.durMs) n.durMs = pi_.durMs; pi_ = n; }
        }
    }
    if (pi_.state != was) dirty_ = true;
    return dirty_;
}

bool Ui::WantsLightOn() const { return !stack_.empty() && stack_.back()->kind == PkWatch && (pi_.state == PPlaying || pi_.state == PBuffering || pi_.state == PLoading); }
void Ui::Foreground(bool) { dirty_ = true; }

bool Ui::VideoRect(int& x, int& y, int& w, int& h) const {
    if (stack_.empty() || stack_.back()->kind != PkWatch || menuOn_ || vw_ <= 0) return false;
    if (pi_.state != PPlaying || sound_) return false;
    x = vx_; y = vy_; w = vw_; h = vh_;
    return true;
}

int Ui::FilmBottom() const {
    int b = H_;
    if (full_ && zoom_ && W_ > H_ && barTicks_) b = BarY(W_, H_);
    if (!toast_.empty() && toastY_ < b) b = toastY_;
    return b;
}

bool Ui::FilmSize(int& w, int& h) const {
    if (stack_.empty() || stack_.back()->kind != PkWatch || vw_ <= 0 || sound_) return false;
    w = vw_; h = vh_;
    return true;
}

// ---------------------------------------------------------------- drawing
void Ui::Icon(Canvas& c, int ic, int x, int y, unsigned rgb) {
    if (ic < 0 || ic >= IcCount) return;
    for (int r = 0; r < 13; r++) {
        const char* s = kIcons[ic][r];
        for (int i = 0; i < 13;) {
            if (s[i] != '#') { i++; continue; }
            int k = i;
            while (k < 13 && s[k] == '#') k++;
            c.Fill(x + i, y + r, k - i, 1, rgb);
            i = k;
        }
    }
}

static Str Dots(int t) { return Str(1 + (t / 2) % 3, '.'); }

void Ui::Layout(Canvas& c, Row& r, int w) {
    if (r.h && r.w == w) return;
    r.w = w;
    int fb = c.LineH(FBody), fs = c.LineH(FSmall);
    switch (r.type) {
    case RtVideo: case RtPlaylist: {
        int tw = w - 100 - 6 - 6 - 6;
        Wrap(c, FBody, r.it.title, tw, 2, r.lines);
        int h = (int)r.lines.size() * fb + (r.it.channel.empty() ? 0 : fs) + (r.it.meta.empty() ? 0 : fs) + 6;
        r.h = h > 62 ? h : 62;
        break; }
    case RtChannel: r.h = 40; break;
    case RtAction: r.h = r.b.empty() ? 28 : fb + fs + 8; break;
    case RtText: Wrap(c, FBody, r.a, w - 16, 60, r.lines); r.h = (int)r.lines.size() * fb + 8; break;
    case RtHeader: r.h = fs + 10; break;
    case RtKey: r.h = fb + 6; break;
    case RtTitle: Wrap(c, FBold, r.a, w - 16, 3, r.lines); r.h = (int)r.lines.size() * c.LineH(FBold) + fs + 8; break;
    case RtStrip: r.h = 34; break;
    case RtComment: Wrap(c, FBody, r.b, w - 16, 14, r.lines); r.h = (int)r.lines.size() * fb + fs * (r.it.meta.empty() ? 1 : 2) + 10; break;
    default: r.h = 24;
    }
}

Str Ui::StripLabel(int i) const {
    switch (kStrip[i]) {
    case AcFull: return "Watch";
    case AcLike: return watch_.likeStatus > 0 ? "Liked" : watch_.likes.empty() ? Str("Like") : watch_.likes;
    case AcDislike: return watch_.likeStatus < 0 ? "Disliked" : "Dislike";
    case AcAddLater: return "Save";
    case AcSubscribe: return watch_.subscribed > 0 ? "Subscribed" : "Subscribe";
    case AcComments: return "Comments";
    default: return "Next";
    }
}

void Ui::DrawStrip(Canvas& c, Page& p, Row&, bool sel, int x, int y, int w) {
    // keep the chosen button in view
    int pos[kStripN], wid[kStripN], total = 6;
    for (int i = 0; i < kStripN; i++) { wid[i] = c.TextW(FSmall, StripLabel(i)) + 16; pos[i] = total; total += wid[i] + 5; }
    int off = 0;
    if (pos[p.strip] + wid[p.strip] + 6 > w) off = pos[p.strip] + wid[p.strip] + 6 - w;
    int bh = c.LineH(FSmall) + 8, by = y + (34 - bh) / 2;
    for (int i = 0; i < kStripN; i++) {
        bool on = sel && i == p.strip;
        bool lit = (kStrip[i] == AcLike && watch_.likeStatus > 0) || (kStrip[i] == AcDislike && watch_.likeStatus < 0);
        int bx = x + pos[i] - off;
        if (bx + wid[i] < 0 || bx > x + w) continue;
        c.Round(bx, by, wid[i], bh, bh / 2, on ? T->accent : T->chip);
        c.Text(FSmall, bx + 8, by + 4, StripLabel(i), on ? 0xffffff : lit ? T->accent : T->chipText, 0);
    }
}

void Ui::DrawRow(Canvas& c, Page& p, Row& r, int i, int x, int y, int w) {
    bool sel = i == p.sel;
    int fb = c.LineH(FBody), fs = c.LineH(FSmall);
    bool strip = r.type == RtStrip;
    if (sel && !strip) {
        c.Fill(x, y, w, r.h, T->sel);
        c.Fill(x, y, 3, r.h, T->accent);
    }
    unsigned tc = T->text, sc = T->sub;
    switch (r.type) {
    case RtVideo: case RtPlaylist: {
        int tx = x + 6, ty = y + (r.h - 56) / 2;
        if (!c.Thumb(r.it.thumb.find("/vi/") != Str::npos ? Small(r.type == RtVideo ? r.it.id : r.it.thumb.substr(r.it.thumb.find("/vi/") + 4, 11)) : r.it.thumb, tx, ty, 100, 56, false))
            c.Fill(tx, ty, 100, 56, T->chip);
        if (!r.it.badge.empty()) {
            int bw = c.TextW(FSmall, r.it.badge) + 6;
            if (bw > 96) bw = 96;
            c.Fill(tx + 100 - bw - 2, ty + 56 - fs - 2, bw, fs, r.it.live ? 0xd81f26 : 0x101010);
            c.Text(FSmall, tx + 100 - bw + 1, ty + 56 - fs - 2, r.it.badge, 0xffffff, bw - 4);
        }
        int lx = x + 112, lw = w - 118, h = (int)r.lines.size() * fb + (r.it.channel.empty() ? 0 : fs) + (r.it.meta.empty() ? 0 : fs);
        int ly = y + (r.h - h) / 2;
        for (size_t k = 0; k < r.lines.size(); k++, ly += fb) c.Text(FBody, lx, ly, r.lines[k], tc, lw);
        if (!r.it.channel.empty()) { c.Text(FSmall, lx, ly, r.it.channel, sc, lw); ly += fs; }
        if (!r.it.meta.empty()) c.Text(FSmall, lx, ly, r.it.meta, sc, lw);
        break; }
    case RtChannel: {
        if (!c.Thumb(r.it.thumb, x + 8, y + 4, 32, 32, true)) c.Round(x + 8, y + 4, 32, 32, 16, T->chip);
        int ly = y + (r.h - fb - (r.it.meta.empty() ? 0 : fs)) / 2;
        c.Text(FBold, x + 48, ly, r.it.title, tc, w - 56);
        if (!r.it.meta.empty()) c.Text(FSmall, x + 48, ly + fb, r.it.meta, sc, w - 56);
        break; }
    case RtAction: {
        Icon(c, r.icon, x + 12, y + (r.h - 13) / 2, sel ? T->accent : sc);
        int ly = y + (r.h - fb - (r.b.empty() ? 0 : fs)) / 2;
        c.Text(FBody, x + 36, ly, r.a, tc, w - 44);
        if (!r.b.empty()) c.Text(FSmall, x + 36, ly + fb, r.b, sc, w - 44);
        break; }
    case RtText:
        for (size_t k = 0; k < r.lines.size(); k++) c.Text(FBody, x + 9, y + 4 + (int)k * fb, r.lines[k], tc, w - 14);
        break;
    case RtHeader: c.Text(FSmall, x + 9, y + 6, r.a, T->accent, w - 16); break;
    case RtKey: {
        int kw = c.TextW(FBold, r.b) + 12; if (kw < 24) kw = 24;
        c.Round(x + 9, y + 2, kw, r.h - 5, 4, T->chip);
        c.Text(FBold, x + 9 + (kw - c.TextW(FBold, r.b)) / 2, y + 3, r.b, T->chipText, 0);
        c.Text(FBody, x + (kw > 46 ? kw + 18 : 64), y + 3, r.a, tc, w - 70);
        break; }
    case RtTitle: {
        int bl = c.LineH(FBold);
        for (size_t k = 0; k < r.lines.size(); k++) c.Text(FBold, x + 9, y + 3 + (int)k * bl, r.lines[k], tc, w - 14);
        c.Text(FSmall, x + 9, y + 3 + (int)r.lines.size() * bl, haveWatch_ ? JoinDot(r.b, "OK for description") : r.b, sc, w - 16);
        break; }
    case RtStrip: DrawStrip(c, p, r, sel, x, y, w); break;
    case RtComment: {
        c.Text(FSmall, x + 9, y + 4, r.a, sc, w - 16);
        for (size_t k = 0; k < r.lines.size(); k++) c.Text(FBody, x + 9, y + 4 + fs + (int)k * fb, r.lines[k], tc, w - 14);
        if (!r.it.meta.empty()) c.Text(FSmall, x + 9, y + 4 + fs + (int)r.lines.size() * fb, r.it.meta, sc, w - 16);
        break; }
    default: break;
    }
    if (r.type != RtStrip && r.type != RtHeader && !sel) c.Fill(x + 6, y + r.h - 1, w - 12, 1, T->line);
}

void Ui::EnsureVisible(Canvas& c, Page& p, int w, int h) {
    int y = 0, total = 0;
    for (size_t i = 0; i < p.rows.size(); i++) {
        Layout(c, p.rows[i], w);
        if ((int)i < p.sel) y += p.rows[i].h;
        total += p.rows[i].h;
    }
    if (p.sel < (int)p.rows.size()) {
        int rh = p.rows[p.sel].h;
        if (rh <= h) {
            // show the heading above the first entry of a group
            int above = p.sel > 0 && p.rows[p.sel - 1].type == RtHeader ? p.rows[p.sel - 1].h : 0;
            if (y - above < p.top) p.top = y - above;
            if (y + rh > p.top + h) p.top = y + rh - h;
        } else {
            if (p.top > y + rh - h) p.top = y + rh - h;
            if (p.top < y) p.top = y;
        }
    }
    if (p.top > total - h) p.top = total - h;
    if (p.top < 0) p.top = 0;
}

void Ui::DrawList(Canvas& c, Page& p, int x, int y, int w, int h) {
    listY_ = y; listH_ = h;
    c.Fill(x, y, w, h, T->bg);
    c.Clip(x, y, w, h);
    if (p.rows.empty()) {
        Str t = p.loading ? "Loading" + Dots(ticks_) : p.error;
        Vec<Str> l;
        Wrap(c, FBody, t, w - 40, 6, l);
        int fb = c.LineH(FBody), ly = y + (h - (int)l.size() * fb) / 2;
        for (size_t i = 0; i < l.size(); i++, ly += fb) c.Text(FBody, x + (p.loading ? w / 2 - 28 : 20), ly, l[i], T->sub, 0);
        c.Clip(0, 0, 0, 0);
        return;
    }
    // drop the scroll bar's width from the rows
    int rw = w - 4, total = 0;
    EnsureVisible(c, p, rw, h);
    int ry = y - p.top;
    for (size_t i = 0; i < p.rows.size(); i++) {
        int rh = p.rows[i].h;
        if (ry + rh > y && ry < y + h) DrawRow(c, p, p.rows[i], (int)i, x, ry, rw);
        ry += rh; total += rh;
    }
    if ((p.more || p.loading) && ry < y + h) c.Text(FSmall, x + w / 2 - 24, ry + 4, "Loading" + Dots(ticks_), T->sub, 0);
    if (total > h) {
        int bh = h * h / total; if (bh < 16) bh = 16;
        c.Fill(x + w - 3, y + (h - bh) * p.top / (total - h), 3, bh, T->sub);
    }
    c.Clip(0, 0, 0, 0);
}

void Ui::DrawTop(Canvas& c, const Str& title) {
    int w = c.W();
    c.Fill(0, 0, w, 24, T->bar);
    int x = 8;
    if (stack_.empty() && tab_ == TabHome) {                 // the app's own mark: a key cap with a play sign
        c.Round(7, 4, 20, 16, 4, T->accent);
        c.Tri(14, 8, 14, 16, 21, 12, 0xffffff);
        x = 33;
    }
    c.Text(FTitle, x, (24 - c.LineH(FTitle)) / 2, title, T->text, w - x - 70);
    Str st;
    if (stack_.empty() && tab_ == TabHome) st = tabs_[0].src == SrcHome ? "For you" : "Popular";
    else if (P().src == SrcSearch && !P().arg2.empty())
        for (int i = 0; i < kFilters; i++) if (P().arg2 == kFilterKeys[i]) st = kFilterNames[i];
    if (!st.empty()) c.Text(FSmall, w - 8 - c.TextW(FSmall, st), (24 - c.LineH(FSmall)) / 2, st, T->sub, 0);
}

void Ui::DrawBottom(Canvas& c) {
    int w = c.W(), y = c.H() - 22, fy = y + (22 - c.LineH(FSmall)) / 2;
    c.Fill(0, y, w, 22, T->bar);
    Str l = menuOn_ ? "Select" : "Options", r = menuOn_ ? "Cancel" : stack_.empty() ? (tab_ == TabHome ? "Exit" : "Home") : "Back";
    c.Text(FSmall, 6, fy, l, T->text, 0);
    c.Text(FSmall, w - 6 - c.TextW(FSmall, r), fy, r, T->text, 0);
    if (stack_.empty() && !menuOn_) {
        static const int ic[] = { IcHome, IcSearch, IcSubs, IcYou };
        int step = w >= 300 ? 44 : 30, x0 = w / 2 - step * 2;
        for (int i = 0; i < 4; i++) {
            int x = x0 + i * step;
            if (i == tab_) c.Round(x + step / 2 - 15, y + 2, 30, 18, 9, T->accent);
            Icon(c, ic[i], x + step / 2 - 6, y + 4, i == tab_ ? 0xffffff : T->sub);
        }
    }
}

void Ui::FitVideo(int x, int y, int w, int h) {
    int fw = pi_.w ? pi_.w : 16, fh = pi_.h ? pi_.h : 9;
    vw_ = w; vh_ = w * fh / fw;
    if (vh_ > h) { vh_ = h; vw_ = h * fw / fh; }
    vw_ &= ~1; vh_ &= ~1;
    vx_ = x + (w - vw_) / 2; vy_ = y + (h - vh_) / 2;
}

void Ui::DrawWatch(Canvas& c) {
    Page& p = P();
    int w = c.W(), h = c.H(), fs = c.LineH(FSmall), fb = c.LineH(FBody);
    bool wide = w > h;
    int vh = w * 9 / 16;
    if (wide && zoom_ && full_) vh = h;
    int bw = w, bh = vh;
    if (!full_) {
        if (wide) { bw = 116; bh = 65; } else { bw = w; bh = vh; }
    }
    c.Fill(0, 0, bw, bh, 0x000000);
    FitVideo(0, 0, bw, bh);
    bool pic = pi_.w > 0 && !sound_ && (pi_.state == PPlaying || pi_.state == PPaused || pi_.state == PBuffering || pi_.state == PEnded);
    if (pic) c.Video(vx_, vy_, vw_, vh_);
    else c.Thumb(Medium(now_.id), 0, 0, bw, bh, false);
    // state over the picture
    Str st;
    if (pi_.state == PLoading || pi_.state == PBuffering) st = (unlocking_ && !pi_.text.empty() ? pi_.text : Str(pi_.state == PLoading ? "Loading" : "Buffering")) + Dots(ticks_);
    else if (pi_.state == PEnded && autoplay_ && endedTicks_ > 0 && haveWatch_ && !pi_.live) st = "Next video in " + Num(endedTicks_ / 4 + 1);
    if (pi_.state == PError && full_) {
        Vec<Str> l; Wrap(c, FBody, pi_.text, w - 48, 4, l);
        int boxh = (int)l.size() * fb + fs + 14, by = (bh - boxh) / 2;
        c.Round(14, by, w - 28, boxh, 6, 0x101010);
        for (size_t i = 0; i < l.size(); i++) c.Text(FBody, 24, by + 6 + (int)i * fb, l[i], 0xffffff, w - 48);
        c.Text(FSmall, 24, by + 8 + (int)l.size() * fb, "OK: try again", 0xbbbbbb, 0);
    } else if (pi_.state == PError) st = "Error";
    if (st.empty() && sound_ && pi_.state == PPlaying) st = "Sound only";
    if (!st.empty()) {
        int tw = c.TextW(FSmall, "Buffering...") + 14; if (c.TextW(FSmall, st) + 14 > tw) tw = c.TextW(FSmall, st) + 14;
        if (tw > bw) tw = bw;
        c.Round((bw - tw) / 2, bh / 2 - fs / 2 - 4, tw, fs + 8, 6, 0x101010);
        c.Text(FSmall, (bw - tw) / 2 + 7, bh / 2 - fs / 2, st, 0xffffff, tw - 8);
    } else if ((pi_.state == PPaused || pi_.state == PEnded) && full_) {
        c.Round(bw / 2 - 18, bh / 2 - 18, 36, 36, 18, 0x101010);
        Icon(c, pi_.state == PPaused ? IcPlay : IcHistory, bw / 2 - 6, bh / 2 - 6, 0xffffff);
    }
    int dur = pi_.durMs > 0 ? pi_.durMs : 1;
    if (full_) {
        bool over = bh >= h;                                 // the film has the whole screen: a bar only for some seconds
        if (over && !barTicks_ && pi_.state != PPaused && pi_.state != PBuffering) return;
        int by = over ? BarY(w, h) : bh;
        c.Fill(0, by, w, h - by, T->bg);
        c.Fill(0, by, w, 4, T->chip);
        c.Fill(0, by, (int)((long long)w * (pi_.bufMs < dur ? pi_.bufMs : dur) / dur), 4, T->sub);
        int px = (int)((long long)w * (pi_.posMs < dur ? pi_.posMs : dur) / dur);
        c.Fill(0, by, px, 4, T->accent);
        c.Fill(px > 4 ? px - 4 : 0, by, 8, 4, T->accent);
        Str tm = Times(pi_);
        int tw = c.TextW(FSmall, tm);
        int ty = by + (wide ? 5 : 8), sy = wide ? h - 22 - fs : ty + c.LineH(FBold);
        c.Text(FSmall, w - 6 - tw, ty + 1, tm, pi_.live ? T->accent : T->sub, 0);
        Icon(c, pi_.state == PPaused || pi_.state == PEnded ? IcPause : IcPlay, 6, ty + 1, T->accent);
        c.Clip(0, by + 4, w, h - by - 4);                    // tall Bangla signs stay off the bar
        c.Text(FBold, 24, ty, now_.title, T->text, w - 24 - tw - 14);
        c.Clip(0, 0, 0, 0);
        if (over) return;
        int lh = c.LineH(FBold);
        c.Text(FSmall, 24, sy, JoinDot(now_.channel, haveWatch_ && !watch_.shortViews.empty() ? watch_.shortViews : now_.meta), T->sub, w - 30);
        if (!wide) {                                         // room for the hints in portrait
            static const char* const hint[] = { "OK  Pause or play", "4 / 6  10 seconds", "0  Sound only, 5  Fill the screen", "Down  Details and Up next" };
            for (int i = 0; i < 4; i++) c.Text(FSmall, 24, ty + lh + fs + 12 + i * (fs + 4), hint[i], T->sub, w - 30);
        }
        DrawBottom(c);
        if (!menuOn_ && wide) {
            Str hnt = "Down: details";
            c.Text(FSmall, (w - c.TextW(FSmall, hnt)) / 2, h - 22 + (22 - fs) / 2, hnt, T->sub, 0);
        }
        return;
    }
    int top = bh;
    if (wide) {
        c.Fill(bw, 0, w - bw, bh, T->bar);
        Vec<Str> l; Wrap(c, FBody, now_.title, w - bw - 14, 2, l);
        int ly = 5;
        for (size_t i = 0; i < l.size(); i++, ly += fb) c.Text(FBody, bw + 8, ly, l[i], T->text, w - bw - 14);
        timeY_ = ly + 2;
        c.Text(FSmall, bw + 8, ly + 2, Times(pi_), pi_.live ? T->accent : T->sub, 0);
    }
    c.Fill(0, top, w, 3, T->chip);
    c.Fill(0, top, (int)((long long)w * (pi_.posMs < dur ? pi_.posMs : dur) / dur), 3, T->accent);
    DrawList(c, p, 0, top + 3, w, h - 22 - top - 3);
    DrawBottom(c);
}

void Ui::DrawMenu(Canvas& c) {
    int w = c.W(), h = c.H(), fb = c.LineH(FBody) + 5;
    int n = (int)menu_.size(), head = menuTitle_.empty() ? 0 : fb;
    int mw = 0;
    for (int i = 0; i < n; i++) { int t = c.TextW(FBody, menu_[i].text) + (menu_[i].key.empty() ? 0 : c.TextW(FBody, menu_[i].key) + 22); if (t > mw) mw = t; }
    if (head) { int t = c.TextW(FBold, menuTitle_); if (t > mw) mw = t; }
    mw += 36; if (mw < 150) mw = 150; if (mw > w - 12) mw = w - 12;
    int room = (h - 22 - 10 - head) / fb, show = n < room ? n : room, first = menuSel_ >= show ? menuSel_ - show + 1 : 0;
    int mh = show * fb + head + 6, y = h - 22 - mh - 2;
    c.Round(4, y, mw, mh, 6, T->sub);
    c.Round(5, y + 1, mw - 2, mh - 2, 5, T->box);
    if (head) c.Text(FBold, 14, y + 5, menuTitle_, T->text, mw - 20);
    for (int i = 0; i < show; i++) {
        int k = first + i, ry = y + 3 + head + i * fb;
        if (k == menuSel_) { c.Fill(5, ry, mw - 2, fb, T->accent); }
        int kw = menu_[k].key.empty() ? 0 : c.TextW(FBody, menu_[k].key);
        c.Text(FBody, 14, ry + 2, menu_[k].text, k == menuSel_ ? 0xffffff : T->text, mw - 20 - kw);
        if (kw) c.Text(FBody, 4 + mw - 12 - kw, ry + 2, menu_[k].key, k == menuSel_ ? 0xffffff : T->sub, 0);
    }
    // more items above or below
    int ax = 4 + mw / 2, at = y + 4 + head, ab = y + mh - 3;
    if (first > 0) { c.Fill(ax - 8, at - 3, 16, 5, T->box); c.Tri(ax - 5, at + 1, ax + 5, at + 1, ax, at - 3, T->accent); }
    if (first + show < n) { c.Fill(ax - 8, ab - 3, 16, 5, T->box); c.Tri(ax - 5, ab - 3, ax + 5, ab - 3, ax, ab + 1, T->accent); }
}

void Ui::DrawToast(Canvas& c) {
    int w = c.W(), tw = c.TextW(FSmall, toast_) + 20, fs = c.LineH(FSmall);
    if (tw > w - 12) tw = w - 12;
    int y = c.H() - 22 - fs - 16;
    toastY_ = y;
    c.Round((w - tw) / 2, y, tw, fs + 10, 8, T->text);
    c.Text(FSmall, (w - tw) / 2 + 10, y + 5, toast_, T->bg, tw - 16);
}

int Ui::DrawTime(Canvas& c, int* r) {
    if (!timeDirty_ || dirty_) return 0;
    timeDirty_ = false;
    if (P().kind != PkWatch || menuOn_ || !toast_.empty() || vw_ <= 0) return 0;
    int w = c.W(), h = c.H(), fs = c.LineH(FSmall), dur = pi_.durMs > 0 ? pi_.durMs : 1, bh = w * 9 / 16;
    bool wide = w > h;
    int px = (int)((long long)w * (pi_.posMs < dur ? pi_.posMs : dur) / dur);
    if (pi_.live) return 0;                                 // nothing moves
    Str tm = Times(pi_);
    if (full_) {
        if (wide && zoom_ && !barTicks_) return 0;
        bh = BarY(w, h);
        int ty = bh + (wide ? 5 : 8), tw = c.TextW(FSmall, tm) + 12;
        c.Fill(0, bh, w, 4, T->chip);
        c.Fill(0, bh, (int)((long long)w * (pi_.bufMs < dur ? pi_.bufMs : dur) / dur), 4, T->sub);
        c.Fill(0, bh, px, 4, T->accent);
        c.Fill(px > 4 ? px - 4 : 0, bh, 8, 4, T->accent);   // the knob keeps to the bar here
        c.Fill(w - tw, ty + 1, tw, fs, T->bg);
        c.Text(FSmall, w - tw + 6, ty + 1, tm, T->sub, 0);
        r[0] = 0; r[1] = bh; r[2] = w; r[3] = 4;
        r[4] = w - tw; r[5] = ty + 1; r[6] = tw; r[7] = fs;
        return 2;
    }
    if (!wide) bh = w * 9 / 16; else bh = 65;
    c.Fill(0, bh, w, 3, T->chip);
    c.Fill(0, bh, px, 3, T->accent);
    r[0] = 0; r[1] = bh; r[2] = w; r[3] = 3;
    if (!wide || timeY_ <= 0) return 1;
    c.Fill(124, timeY_, w - 124, fs, T->bar);
    c.Text(FSmall, 124, timeY_, tm, T->sub, 0);
    r[4] = 124; r[5] = timeY_; r[6] = w - 124; r[7] = fs;
    return 2;
}

void Ui::Draw(Canvas& c) {
    W_ = c.W(); H_ = c.H(); timeDirty_ = false;
    Page& p = P();
    vw_ = 0;
    if (p.kind == PkWatch) DrawWatch(c);
    else {
        DrawTop(c, p.title);
        DrawList(c, p, 0, 24, W_, H_ - 46);
        DrawBottom(c);
    }
    if (menuOn_) DrawMenu(c);
    if (menuOn_) DrawBottom(c);
    if (!toast_.empty()) DrawToast(c);
    dirty_ = false;
}

} // namespace kt
