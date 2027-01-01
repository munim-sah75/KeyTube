// KeyTube for S60 3rd Edition: application, screen, keys, network and thumbnails around ui/ui.cpp.
#include <aknapp.h>
#include <akndoc.h>
#include <aknappui.h>
#include <aknutils.h>
#include <aknquerydialog.h>
#include <avkon.hrh>
#include <eikstart.h>
#include <eikenv.h>
#include <coecntrl.h>
#include <w32std.h>
#include <fbs.h>
#include <bitdev.h>
#include <bitstd.h>
#include <imageconversion.h>
#include <utf.h>
#include <hal.h>
#include <e32math.h>
#include <keytube.rsg>
#include "ui.h"
#include "version.h"
#include "net.h"
#include "auth.h"
#include "storage.h"
#include "log.h"
#include "volkeys.h"
#include "kplayer.h"
#include "unlock.h"
#include "bntext.h"
#include "../bn/ktbn.h"

using yt::Str;
const TUid KUidKeyTube = { 0xE72B4C50 };
_LIT(KSettingsName, "settings.txt");

static TPtrC8 Ptr(const Str& s) { return TPtrC8((const TUint8*)s.data(), s.size()); }
static Str FromDes(const TDesC& a)
{
    HBufC8* h = HBufC8::New(a.Length() * 3 + 4);
    if (!h) return Str();
    TPtr8 p = h->Des();
    CnvUtfConverter::ConvertFromUnicodeToUtf8(p, a);
    Str s((const char*)p.Ptr(), p.Length());
    delete h;
    return s;
}
// UTF-8 to the phone's text, without emoji and joining marks its fonts do not have
static void ToDes(const Str& s, TDes& out)
{
    out.Zero();
    const TUint8* p = (const TUint8*)s.data(), *e = p + s.size();
    while (p < e && out.Length() < out.MaxLength()) {
        TUint c = *p++;
        if (c >= 0x80) {
            TInt n = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
            c &= 0x3F >> n;
            while (n-- && p < e) c = (c << 6) | (*p++ & 0x3F);
            if (c >= 0x10000 || c == 0x200D || (c >= 0xFE00 && c <= 0xFE0F) || c < 0x80) continue;
        } else if (c < 0x20) c = ' ';
        out.Append((TUint16)c);
    }
}

// ------------------------------------------------------------------ thumbnails: small, in memory
const TInt KThumbs = 48;
class CThumbs : public CActive
{
public:
    CThumbs(RFs& aFs, TDisplayMode aMode) : CActive(EPriorityLow), iFs(aFs), iMode(aMode) { CActiveScheduler::Add(this); }
    ~CThumbs()
    {
        Cancel();
        delete iDec; delete iRaw; delete iSrc;
        for (TInt i = 0; i < iE.Count(); i++) { delete iE[i]->iUrl; delete iE[i]->iBmp; delete iE[i]; }
        iE.Close();
    }
    CFbsBitmap* Find(const Str& aUrl, TInt aW, TInt aH)
    {
        TEnt* e = NULL;
        for (TInt i = 0; i < iE.Count(); i++)
            if (iE[i]->iW == aW && iE[i]->iH == aH && *iE[i]->iUrl == Ptr(aUrl)) { e = iE[i]; break; }
        if (!e) {
            if (iE.Count() >= KThumbs) DropOldest();
            e = new TEnt;
            if (!e) return NULL;
            e->iUrl = Ptr(aUrl).Alloc();
            e->iBmp = NULL; e->iW = aW; e->iH = aH; e->iReq = 0; e->iState = EWant; e->iTries = 0;
            if (!e->iUrl || iE.Append(e) != KErrNone) { delete e->iUrl; delete e; return NULL; }
        }
        e->iUse = ++iClock;
        if (e->iState == EReady) return e->iBmp;
        Pump();
        return NULL;
    }
    void Pump()
    {
        TInt busy = 0;
        for (TInt i = 0; i < iE.Count(); i++) if (iE[i]->iState == EAsked) busy++;
        while (busy < 3 && iNet && !iNet->Offline()) {
            TEnt* best = NULL;                        // the ones asked for last are on the screen now
            for (TInt i = 0; i < iE.Count(); i++)
                if (iE[i]->iState == EWant && (!best || iE[i]->iUse > best->iUse)) best = iE[i];
            if (!best || iClock - best->iUse > 24) return;
            TInt id = iNet->GetThumb(*best->iUrl);
            if (id <= 0) return;
            best->iReq = id; best->iState = EAsked;
            busy++;
        }
    }
    TBool NetDone(TInt aId, TInt aErr, const TDesC8& aBody)
    {
        TEnt* e = NULL;
        for (TInt i = 0; i < iE.Count(); i++) if (iE[i]->iState == EAsked && iE[i]->iReq == aId) { e = iE[i]; break; }
        if (!e) return EFalse;
        if (aErr || !aBody.Length()) { e->iState = ++e->iTries < 3 ? EWant : EBad; Pump(); return ETrue; }
        e->iData = aBody.Alloc();
        e->iState = e->iData ? EGot : EBad;
        Decode();
        Pump();
        return ETrue;
    }
    CNet* iNet;
    TCallBack iReady;
private:
    enum { EWant, EAsked, EGot, EReady, EBad };
    struct TEnt { HBufC8* iUrl; HBufC8* iData; CFbsBitmap* iBmp; TInt iW, iH, iReq, iState, iTries, iUse; TEnt() : iData(NULL) {} ~TEnt() { delete iData; } };
    void DropOldest()
    {
        TInt k = -1;
        for (TInt i = 0; i < iE.Count(); i++) if (iE[i] != iCur && iE[i]->iState != EAsked && (k < 0 || iE[i]->iUse < iE[k]->iUse)) k = i;
        if (k < 0) return;
        delete iE[k]->iUrl; delete iE[k]->iBmp; delete iE[k];
        iE.Remove(k);
    }
    void Decode()
    {
        while (!IsActive()) {
            iCur = NULL;
            for (TInt i = 0; i < iE.Count(); i++) if (iE[i]->iState == EGot && (!iCur || iE[i]->iUse > iCur->iUse)) iCur = iE[i];
            if (!iCur) return;
            delete iDec; iDec = NULL; delete iRaw; iRaw = NULL; delete iSrc; iSrc = NULL;
            iRaw = iCur->iData; iCur->iData = NULL;
            TRAPD(e, StartL());
            if (e != KErrNone) { iCur->iState = EBad; continue; }
            SetActive();
        }
    }
    void StartL()
    {
        iDec = CImageDecoder::DataNewL(iFs, *iRaw);
        TSize s = iDec->FrameInfo().iOverallSizeInPixels;
        iSrc = new (ELeave) CFbsBitmap;
        User::LeaveIfError(iSrc->Create(s, EColor16M));
        iDec->Convert(&iStatus, *iSrc);
    }
    void RunL()
    {
        TInt err = iStatus.Int();
        delete iDec; iDec = NULL;
        delete iRaw; iRaw = NULL;
        if (iCur) {
            if (err == KErrNone || err == KErrUnderflow) { TRAPD(e, ScaleL()); err = e; }
            iCur->iState = err == KErrNone ? EReady : EBad;
            iCur = NULL;
        }
        delete iSrc; iSrc = NULL;
        iReady.CallBack();
        Decode();
    }
    void ScaleL()       // centre crop to the wanted shape, averaged over 2 x 2 points
    {
        TInt w = iCur->iW, h = iCur->iH;
        TSize s = iSrc->SizeInPixels();
        if (s.iWidth < 2 || s.iHeight < 2) User::Leave(KErrCorrupt);
        // YouTube's 4:3 "default.jpg" has black bars above and below a 16:9 picture
        TInt cw = s.iWidth, ch = s.iWidth * h / w;
        if (ch > s.iHeight) { ch = s.iHeight; cw = s.iHeight * w / h; }
        TInt x0 = (s.iWidth - cw) / 2, y0 = (s.iHeight - ch) / 2;
        CFbsBitmap* b = new (ELeave) CFbsBitmap;
        CleanupStack::PushL(b);
        User::LeaveIfError(b->Create(TSize(w, h), iMode));
        TInt ss = CFbsBitmap::ScanLineLength(s.iWidth, EColor16M), ds = CFbsBitmap::ScanLineLength(w, iMode);
        iSrc->LockHeap();
        const TUint8* base = (const TUint8*)iSrc->DataAddress();
        TUint8* dbase = (TUint8*)b->DataAddress();
        for (TInt y = 0; y < h; y++) {
            TInt fy = (y0 << 8) + ((y * 2 + 1) * (ch << 8)) / (h * 2) - 128;
            if (fy < 0) fy = 0;
            TInt sy = fy >> 8, wy = fy & 255, sy1 = sy + 1 < s.iHeight ? sy + 1 : sy;
            const TUint8* a = base + sy * ss, *c = base + sy1 * ss;
            TUint8* d8 = dbase + y * ds;
            for (TInt x = 0; x < w; x++) {
                TInt fx = (x0 << 8) + ((x * 2 + 1) * (cw << 8)) / (w * 2) - 128;
                if (fx < 0) fx = 0;
                TInt sx = fx >> 8, wx = fx & 255, sx1 = sx + 1 < s.iWidth ? sx + 1 : sx;
                TInt o[3];                              // blue, green, red
                for (TInt k = 0; k < 3; k++) {
                    TInt t = a[sx * 3 + k] * (256 - wx) + a[sx1 * 3 + k] * wx, u = c[sx * 3 + k] * (256 - wx) + c[sx1 * 3 + k] * wx;
                    o[k] = (t * (256 - wy) + u * wy) >> 16;
                }
                if (iMode == EColor16MU) ((TUint32*)d8)[x] = 0xff000000 | (o[2] << 16) | (o[1] << 8) | o[0];
                else ((TUint16*)d8)[x] = (TUint16)(((o[2] & 0xf8) << 8) | ((o[1] & 0xfc) << 3) | (o[0] >> 3));
            }
        }
        iSrc->UnlockHeap();
        CleanupStack::Pop(b);
        delete iCur->iBmp;
        iCur->iBmp = b;
    }
    void DoCancel() { if (iDec) iDec->Cancel(); }
    RFs& iFs;
    TDisplayMode iMode;
    RPointerArray<TEnt> iE;
    TInt iClock;
    TEnt* iCur;
    CImageDecoder* iDec;
    HBufC8* iRaw;
    CFbsBitmap* iSrc;
};

// ------------------------------------------------------------------ the screen
class CKtView : public CCoeControl, public kt::Canvas, public kt::UiHost, public MNetObserver,
                public MVolKeyObserver, public MKPlayerObserver
{
public:
    void ConstructL();
    ~CKtView();
    void Foreground(TBool aOn);
    void Exit2();
    void Command(TInt aKey) { iUi->KeyPress(aKey, 0); Show(); }
    // CCoeControl
    TKeyResponse OfferKeyEventL(const TKeyEvent& aKey, TEventCode aType);
    void Draw(const TRect& aRect) const;
    void SizeChanged();
    void HandleResourceChange(TInt aType);
    // Canvas
    int W() { return iSize.iWidth; }
    int H() { return iSize.iHeight; }
    void Fill(int x, int y, int w, int h, unsigned rgb);
    void Round(int x, int y, int w, int h, int r, unsigned rgb);
    void Tri(int x0, int y0, int x1, int y1, int x2, int y2, unsigned rgb);
    void Text(int font, int x, int y, const Str& s, unsigned rgb, int maxw);
    int TextW(int font, const Str& s);
    TInt PlainW(int font, const Str& s);
    void Plain(int font, int x, int y, const Str& s, unsigned rgb, int maxw);
    static void Ink(void* ctx, int x, int y, int w, int h, const unsigned char* a);
    unsigned iInk; TUint8* iInkBase; TInt iInkLine;
    int LineH(int font) { return iLine[font]; }
    bool Thumb(const Str& url, int x, int y, int w, int h, bool round);
    void Video(int x, int y, int w, int h);
    void Clip(int x, int y, int w, int h);
    // UiHost
    int Send(const yt::Request& r, bool urgent);
    void CancelReq(int id) { iNet->Cancel(id); }
    void AskText(const Str& title, const Str& initial);
    void Play(const yt::VFormat& v, const yt::VFormat& a, const Str& ua, int startMs);
    void PlayLive(const yt::VFormat& v, const yt::VFormat& a, const Str& hls, const Str& ua, int maxH);
    void SoundOnly(bool on) { iPlayer->SoundOnly(on); }
    void FrameRate(int mode) { iPlayer->FrameRate(mode); }
    void Pause(bool on) { iPlayer->Pause(on); }
    void Seek(int ms) { iPlayer->Seek(ms); }
    void Stop() { iPlayer->Stop(); }
    void Volume(int step);
    int VolumeNow() { return iVol; }
    void GetPlay(kt::PlayInfo& o) { iPlayer->Get(o); }
    void SaveSettings(const Str& text);
    Str ReadCookie();
    int CookieState() { return iCookie; }
    void MobileData(bool aOn);
    Str CookiePath();
    void Unlock(const Str& player, const yt::Vec<Str>& in) { iUnlock->Start(player, in); }
    int UnlockState(yt::Vec<Str>& out, Str& text) { return iUnlock->State(out, text); }
    long Now();
    unsigned Random() { return (unsigned)Math::Random(); }
    void Exit();
    void Log(const Str& line) { LogLine(line.c_str()); }
    // others
    void NetDone(TInt aId, TInt aErr, TInt aHttp, const TDesC8& aBody);
    void VolumeKey(TInt aDir);
    void MediaKey(TInt aCmd);
    void PlayerPicture();
private:
    void MakeSurfaceL();
    void Show();                    // draws the user interface again if something changed
    void Blit(TBool aVideoToo);
    static TInt TickCb(TAny* a);
    static void Breath();
    static TInt FastCb(TAny* a);
    static TInt AskCb(TAny* a);
    static TInt ThumbCb(TAny* a);
    static TInt ExitCb(TAny* a);
    void AskNow();
    kt::Ui* iUi;
    CNet* iNet;
    CThumbs* iThumbs;
    CKPlayer* iPlayer;
    CUnlock* iUnlock;
    CVolKeys* iVolKeys;
    CFbsBitmap* iBack;
    CFbsBitmapDevice* iDev;
    CFbsBitGc* iGc;
    CFont* iFont[4];
    TInt iLine[4], iAsc[4];
    TInt16 iWid[4][128];
    TSize iSize;
    TDisplayMode iMode;
    CPeriodic* iTick; CPeriodic* iFast; CAsyncCallBack* iAsk; CAsyncCallBack* iExit;
    TBuf<60> iAskTitle; TBuf<160> iAskText;
    TInt iVol, iBeat;
    TBool iFore, iInDialog, iThumbNew, iStarted;
    TInt iCookie, iTicks;
    TRect iClip;                    // empty: the whole screen
    TRect iVideo;                   // where the film was drawn last
};

void CKtView::ConstructL()
{
    CreateWindowL();
    iVol = 6;
    iFore = ETrue;
    TInt mode = CCoeEnv::Static()->ScreenDevice()->DisplayMode();
    iMode = mode == EColor16MU || mode == EColor16MA || mode == EColor16M || mode == 13 /* EColor16MAP */ ? EColor16MU : EColor64K;
    // the phone's own typeface at the sizes the layout needs
    const CFont* sys = AknLayoutUtils::FontFromId(EAknLogicalFontSecondaryFont);
    TFontSpec fs = sys->FontSpecInTwips();
    static const TInt px[4] = { 13, 15, 15, 17 };
    CWsScreenDevice* sd = iCoeEnv->ScreenDevice();
    for (TInt i = 0; i < 4; i++) {
        TFontSpec f(fs.iTypeface.iName, px[i]);
        f.iFontStyle.SetStrokeWeight(i >= 2 ? EStrokeWeightBold : EStrokeWeightNormal);
        f.iFontStyle.SetBitmapType(EAntiAliasedGlyphBitmap);
        User::LeaveIfError(sd->GetNearestFontInPixels(iFont[i], f));
        iAsc[i] = iFont[i]->AscentInPixels();
        iLine[i] = iAsc[i] + iFont[i]->DescentInPixels() + 1;
        if (iLine[i] > px[i] + 3) iLine[i] = px[i] + 3;
        for (TInt c = 0; c < 128; c++) iWid[i][c] = (TInt16)(c < 32 ? 0 : iFont[i]->CharWidthInPixels(TChar(c)));
    }
    SetRect(TRect(TPoint(0, 0), sd->SizeInPixels()));
    MakeSurfaceL();
    RFs& rfs = iCoeEnv->FsSession();
    StorageInit(rfs);
    LogTrim();
    LogF("KeyTube " KT_VERSION " start, screen %dx%d mode %d, fonts %d/%d %d/%d", iSize.iWidth, iSize.iHeight, mode, iAsc[0], iLine[0], iAsc[1], iLine[1]);
    iNet = CNet::NewL(*this);
    iThumbs = new (ELeave) CThumbs(rfs, iMode);
    iThumbs->iNet = iNet;
    iThumbs->iReady = TCallBack(ThumbCb, this);
    iPlayer = CKPlayer::NewL(*this, iMode == EColor16MU);
    iPlayer->SetNet(iNet);
    iUnlock = new (ELeave) CUnlock(iNet);
    iVolKeys = CVolKeys::NewL(*this);
    iAsk = new (ELeave) CAsyncCallBack(TCallBack(AskCb, this), CActive::EPriorityLow);
    iExit = new (ELeave) CAsyncCallBack(TCallBack(ExitCb, this), CActive::EPriorityLow);
    iUi = new (ELeave) kt::Ui(*this);
    Str set;
    TFileName path(StorageDataDir());
    rfs.MkDirAll(path);
    path.Append(KSettingsName);
    RFile f;
    if (f.Open(rfs, path, EFileRead | EFileShareAny) == KErrNone) {
        TInt n = 0;
        f.Size(n);
        HBufC8* h = n > 0 && n < 16384 ? HBufC8::New(n) : NULL;
        if (h) { TPtr8 p = h->Des(); if (f.Read(p) == KErrNone) set = Str((const char*)p.Ptr(), p.Length()); delete h; }
        f.Close();
    }
    iUi->Start(set);
    iStarted = ETrue;
    ActivateL();
    iTick = CPeriodic::NewL(CActive::EPriorityStandard);
    iTick->Start(250000, 250000, TCallBack(TickCb, this));
    iFast = CPeriodic::NewL(CActive::EPriorityStandard + 1);
    iFast->Start(20000, 20000, TCallBack(FastCb, this));
    TInt e = iVolKeys->Start();
    if (e) LogF("volume keys: %d", e);
    Show();
}

CKtView::~CKtView()
{
    delete iTick; delete iFast; delete iAsk; delete iExit;
    if (iPlayer) iPlayer->Stop();
    delete iUi;
    delete iVolKeys;
    delete iPlayer;
    delete iUnlock;
    delete iThumbs;
    delete iNet;
    delete iGc; delete iDev; delete iBack;
    CWsScreenDevice* sd = iCoeEnv->ScreenDevice();
    for (TInt i = 0; i < 4; i++) if (iFont[i]) sd->ReleaseFont(iFont[i]);
}

void CKtView::MakeSurfaceL()
{
    TSize s = Size();
    if (iBack && s == iSize) return;
    delete iGc; iGc = NULL; delete iDev; iDev = NULL; delete iBack; iBack = NULL;
    iBack = new (ELeave) CFbsBitmap;
    User::LeaveIfError(iBack->Create(s, iMode));
    iDev = CFbsBitmapDevice::NewL(iBack);
    User::LeaveIfError(iDev->CreateContext(iGc));
    iSize = s;
}

void CKtView::SizeChanged() { if (iBack) { TRAP_IGNORE(MakeSurfaceL()); if (iUi) { iUi->Foreground(true); Show(); } } }
void CKtView::HandleResourceChange(TInt aType)
{
    CCoeControl::HandleResourceChange(aType);
    if (aType == KEikDynamicLayoutVariantSwitch) SetRect(TRect(TPoint(0, 0), iCoeEnv->ScreenDevice()->SizeInPixels()));
}

// ---- Canvas
static TRgb Rgb(unsigned c) { return TRgb((c >> 16) & 255, (c >> 8) & 255, c & 255); }
void CKtView::Clip(int x, int y, int w, int h) { iClip = w ? TRect(TPoint(x, y), TSize(w, h)) : TRect(); if (w) iGc->SetClippingRect(TRect(TPoint(x, y), TSize(w, h))); else iGc->CancelClippingRect(); }
void CKtView::Fill(int x, int y, int w, int h, unsigned rgb)
{
    if (w <= 0 || h <= 0) return;
    iGc->SetPenStyle(CGraphicsContext::ENullPen);
    iGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iGc->SetBrushColor(Rgb(rgb));
    iGc->DrawRect(TRect(TPoint(x, y), TSize(w, h)));
}
void CKtView::Round(int x, int y, int w, int h, int r, unsigned rgb)
{
    if (w <= 0 || h <= 0) return;
    iGc->SetPenStyle(CGraphicsContext::ENullPen);
    iGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iGc->SetBrushColor(Rgb(rgb));
    if (r * 2 >= w && r * 2 >= h) iGc->DrawEllipse(TRect(TPoint(x, y), TSize(w, h)));
    else iGc->DrawRoundRect(TRect(TPoint(x, y), TSize(w, h)), TSize(r, r));
}
void CKtView::Tri(int x0, int y0, int x1, int y1, int x2, int y2, unsigned rgb)
{
    TPoint p[3] = { TPoint(x0, y0), TPoint(x1, y1), TPoint(x2, y2) };
    iGc->SetPenStyle(CGraphicsContext::ENullPen);
    iGc->SetBrushStyle(CGraphicsContext::ESolidBrush);
    iGc->SetBrushColor(Rgb(rgb));
    iGc->DrawPolygon(p, 3);
}
// The phone has no Bangla letters: those words are drawn by bn/ (HarfBuzz and an own font)
int CKtView::TextW(int font, const Str& s)
{
    if (!yt::HasBn(s)) return PlainW(font, s);
    TInt w = 0;
    for (size_t i = 0; i < s.size();) {
        bool bn;
        size_t e = yt::NextRun(s, i, bn);
        w += bn ? ktbn_word(font, s.data() + i, e - i, 0, 0, NULL, NULL) : PlainW(font, s.substr(i, e - i));
        i = e;
    }
    return w;
}
void CKtView::Ink(void* aCtx, int x, int y, int w, int h, const unsigned char* a)
{
    CKtView* v = (CKtView*)aCtx;
    TRect c(v->iClip.IsEmpty() ? TRect(v->iSize) : v->iClip);
    c.Intersection(TRect(v->iSize));
    TInt r = (v->iInk >> 16) & 255, g = (v->iInk >> 8) & 255, b = v->iInk & 255;
    for (TInt j = 0; j < h; j++, a += w) {
        if (y + j < c.iTl.iY || y + j >= c.iBr.iY) continue;
        TInt i0 = Max(0, c.iTl.iX - x), i1 = Min(w, c.iBr.iX - x);
        TUint8* line = v->iInkBase + (y + j) * v->iInkLine;
        if (v->iMode == EColor16MU) {
            TUint32* p = (TUint32*)line + x;
            for (TInt i = i0; i < i1; i++) {
                TInt k = a[i];
                if (!k) continue;
                TUint32 o = p[i];
                TInt q = 256 - k - (k >> 7); k = 256 - q;
                p[i] = 0xff000000 | (((((o >> 16) & 255) * q + r * k) >> 8) << 16) | (((((o >> 8) & 255) * q + g * k) >> 8) << 8) | (((o & 255) * q + b * k) >> 8);
            }
        } else {
            TUint16* p = (TUint16*)line + x;
            for (TInt i = i0; i < i1; i++) {
                TInt k = a[i];
                if (!k) continue;
                TInt o = p[i], q = 256 - k - (k >> 7); k = 256 - q;
                TInt R = ((o >> 8 & 0xf8) * q + r * k) >> 8, G = ((o >> 3 & 0xfc) * q + g * k) >> 8, B = ((o << 3 & 0xf8) * q + b * k) >> 8;
                p[i] = (TUint16)((R & 0xf8) << 8 | (G & 0xfc) << 3 | B >> 3);
            }
        }
    }
}
void CKtView::Text(int font, int x, int y, const Str& s, unsigned rgb, int maxw)
{
    if (!yt::HasBn(s)) { Plain(font, x, y, s, rgb, maxw); return; }
    TInt dots = iWid[font][(TInt)'.'] * 3, end = x + maxw;
    TBool cut = maxw > 0 && TextW(font, s) > maxw;
    for (size_t i = 0; i < s.size();) {
        bool bn;
        size_t e = yt::NextRun(s, i, bn);
        Str r = s.substr(i, e - i);
        TInt w = bn ? ktbn_word(font, r.data(), r.size(), 0, 0, NULL, NULL) : PlainW(font, r);
        if (cut && x + w > end - dots) {
            if (bn) Plain(font, x, y, "...", rgb, 0);
            else Plain(font, x, y, r, rgb, end - x);
            return;
        }
        if (bn) {
            iBack->LockHeap();
            iInk = rgb;
            iInkBase = (TUint8*)iBack->DataAddress();
            iInkLine = CFbsBitmap::ScanLineLength(iSize.iWidth, iMode);
            ktbn_word(font, r.data(), r.size(), x, y + iAsc[font], Ink, this);
            iBack->UnlockHeap();
        } else Plain(font, x, y, r, rgb, 0);
        x += w;
        i = e;
    }
}
TInt CKtView::PlainW(int font, const Str& s)
{
    TInt w = 0;
    size_t i = 0;
    for (; i < s.size() && (TUint8)s[i] < 128; i++) w += iWid[font][(TUint8)s[i]];
    if (i == s.size()) return w;
    TBuf<256> t;
    ToDes(s, t);
    return iFont[font]->TextWidthInPixels(t);
}
void CKtView::Plain(int font, int x, int y, const Str& s, unsigned rgb, int maxw)
{
    TBuf<256> t;
    ToDes(s, t);
    const CFont* f = iFont[font];
    if (maxw > 0 && f->TextWidthInPixels(t) > maxw) {
        TInt dots = iWid[font][(TInt)'.'] * 3;
        TInt n = f->TextCount(t, maxw > dots ? maxw - dots : 0);
        if (n > t.MaxLength() - 3) n = t.MaxLength() - 3;
        t.SetLength(n);
        t.Append(_L("..."));
    }
    iGc->UseFont(f);
    iGc->SetPenStyle(CGraphicsContext::ESolidPen);
    iGc->SetBrushStyle(CGraphicsContext::ENullBrush);
    iGc->SetPenColor(Rgb(rgb));
    iGc->DrawText(t, TPoint(x, y + iAsc[font]));
    iGc->DiscardFont();
}
bool CKtView::Thumb(const Str& url, int x, int y, int w, int h, bool round)
{
    if (url.empty()) return false;
    CFbsBitmap* b = iThumbs->Find(url, w, h);
    if (!b) return false;
    if (!round) { iGc->BitBlt(TPoint(x, y), b); return true; }
    TInt r = w / 2;                                  // a disc, row by row
    for (TInt j = 0; j < h; j++) {
        TInt d = 2 * j + 1 - h, in = r;
        while (in > 0 && (2 * in - 1) * (2 * in - 1) + d * d > w * w) in--;
        iGc->BitBlt(TPoint(x + r - in, y + j), b, TRect(TPoint(r - in, j), TSize(in * 2, 1)));
    }
    return true;
}
void CKtView::Video(int x, int y, int w, int h)
{
    iVideo = TRect(TPoint(x, y), TSize(w, h));
    TSize s;
    CFbsBitmap* b = iPlayer->Picture(s);
    if (!b) return;
    if (s == TSize(w, h)) iGc->BitBlt(TPoint(x, y), b, TRect(s));
    else iGc->DrawBitmap(iVideo, b, TRect(s));
}

// ---- drawing on the screen
void CKtView::Show()
{
    if (!iStarted || !iFore || !iGc) return;
    if (!iUi->Dirty()) {
        int r[8];                                       // only the clock moved: a small part of the screen
        int n = iUi->DrawTime(*this, r);
        if (!n || !IsActivated()) return;
        ActivateGc();
        for (TInt i = 0; i < n; i++) {
            TRect q(TPoint(r[i * 4], r[i * 4 + 1]), TSize(r[i * 4 + 2], r[i * 4 + 3]));
            Window().Invalidate(q);
            Window().BeginRedraw(q);
            SystemGc().BitBlt(q.iTl, iBack, q);
            Window().EndRedraw();
        }
        DeactivateGc();
        return;
    }
    iUi->Draw(*this);
    int fw, fh;
    if (iUi->FilmSize(fw, fh)) iPlayer->SetPictureSize(fw, fh);
    else iPlayer->SetPictureSize(0, 0);
    if (IsActivated()) {
        Window().Invalidate();
        ActivateGc();
        Window().BeginRedraw();
        SystemGc().BitBlt(TPoint(0, 0), iBack);
        Window().EndRedraw();
        DeactivateGc();
    }
}
void CKtView::Draw(const TRect&) const { SystemGc().BitBlt(TPoint(0, 0), iBack); }

void CKtView::PlayerPicture()
{
    int x, y, w, h;
    if (!iFore || iInDialog) return;
    if (!iUi->VideoRect(x, y, w, h)) { iUi->Foreground(true); return; }    // a menu lies over the film: the next tick draws all
    TSize s;
    CFbsBitmap* b = iPlayer->Picture(s);
    if (!b) return;
    TRect r(TPoint(x, y), TSize(w, h));
    TInt low = iUi->FilmBottom();                       // the time bar or a message lies over the lower part
    if (low <= y) return;
    // straight to the window: one copy less. Show() draws the film into the back picture when it needs it.
    TRect vis(r);
    if (vis.iBr.iY > low) vis.iBr.iY = low;
    Window().Invalidate(vis);
    ActivateGc();
    Window().BeginRedraw(vis);
    if (s == TSize(w, h)) SystemGc().BitBlt(TPoint(x, y), b, TRect(s));
    else SystemGc().DrawBitmap(r, b, TRect(s));
    Window().EndRedraw();
    DeactivateGc();
    iCoeEnv->WsSession().Flush();
}

TInt CKtView::FastCb(TAny* a) { ((CKtView*)a)->iPlayer->Poll(); return 1; }
TInt CKtView::ThumbCb(TAny* a) { ((CKtView*)a)->iThumbNew = ETrue; return 0; }
TInt CKtView::TickCb(TAny* a)
{
    CKtView* v = (CKtView*)a;
    if (v->iInDialog) return 1;
    v->iUi->Tick();
    if (++v->iTicks % 1200 == 0) LogTrim();                      // every 5 minutes
    if (v->iThumbNew) { v->iThumbNew = EFalse; v->iUi->Foreground(true); }
    if (v->iFore && v->iUi->WantsLightOn() && (++v->iBeat & 7) == 0) User::ResetInactivityTime();
    v->Show();
    return 1;
}

void CKtView::Foreground(TBool aOn)
{
    iFore = aOn;
    if (!iStarted) return;
    if (!aOn) iPlayer->SetPictureSize(0, 0);            // sound goes on in the background
    else { iUi->Foreground(true); Show(); }
}

// ---- keys
TKeyResponse CKtView::OfferKeyEventL(const TKeyEvent& k, TEventCode aType)
{
    if (aType != EEventKey || !iStarted) return EKeyWasNotConsumed;
    TInt key = kt::KNone;
    TUint ch = 0;
    switch (k.iCode) {
    case EKeyUpArrow: key = kt::KUp; break;
    case EKeyDownArrow: key = kt::KDown; break;
    case EKeyLeftArrow: key = kt::KLeft; break;
    case EKeyRightArrow: key = kt::KRight; break;
    case EKeyDevice3: case EKeyEnter: case EKeyLineFeed: key = kt::KOk; break;
    case EKeyDevice0: key = kt::KMenu; break;
    case EKeyDevice1: case EKeyBackspace: case EKeyDelete: key = kt::KBack; break;
    case EKeyIncVolume: key = kt::KVolUp; break;
    case EKeyDecVolume: key = kt::KVolDown; break;
    default:
        if (k.iCode >= 0x20 && k.iCode < 0xF000) { key = kt::KChar; ch = k.iCode; }
        break;
    }
    if (key == kt::KNone) return EKeyWasNotConsumed;
    if (k.iRepeats && (key == kt::KOk || key == kt::KMenu || key == kt::KBack || key == kt::KChar)) return EKeyWasConsumed;
    iUi->KeyPress(key, ch);
    Show();
    return EKeyWasConsumed;
}
void CKtView::VolumeKey(TInt aDir) { if (!iFore && !iPlayer) return; iUi->KeyPress(aDir > 0 ? kt::KVolUp : kt::KVolDown, 0); Show(); }
void CKtView::MediaKey(TInt aCmd)
{
    TInt k = aCmd == 4 ? kt::KNext : aCmd == 5 ? kt::KPrev : kt::KPlayPause;
    iUi->KeyPress(k, 0);
    Show();
}

// ---- UiHost
int CKtView::Send(const yt::Request& r, bool urgent)
{
    TInt pr = urgent ? KNetPrioUser : KNetPrioPrefetch;
    if (urgent && iNet->Offline()) iNet->RetryNow();            // the user asked: do not wait for the next automatic try
    Str h = r.headers;
    if (r.url.find("youtube.com/") != Str::npos) { if (!h.empty()) h += "\r\n"; h += "Accept-Encoding: gzip"; }     // packed: a sixth of the size
    return r.body.empty() ? iNet->Get(Ptr(r.url), Ptr(h), pr) : iNet->Post(Ptr(r.url), Ptr(h), Ptr(r.body), pr);
}
static CKtView* Breather;
static TUint32 BreathAt;
void CKtView::Breath()
{
    TUint32 t = User::NTickCount();
    if (t - BreathAt < 8) return;
    Breather->iPlayer->ShowDue();
    BreathAt = User::NTickCount();
}
void CKtView::NetDone(TInt aId, TInt aErr, TInt aHttp, const TDesC8& aBody)
{
    if (iPlayer->NetDone(aId, aErr, aHttp, aBody)) return;
    if (iThumbs->NetDone(aId, aErr, aBody)) return;
    if (iUnlock->NetDone(aId, aErr, aHttp)) { Show(); return; }
    TUint32 t = User::NTickCount();
    if (iPlayer->Active()) { Breather = this; yt::gBreath = Breath; }       // the film goes on while a long answer is read
    iUi->Reply(aId, aErr, aHttp, Str((const char*)aBody.Ptr(), aBody.Length()));
    yt::gBreath = 0;
    if (aBody.Length() > 50000) LogF("ui: answer of %d KB read in %d ms", aBody.Length() / 1024, User::NTickCount() - t);
    Show();
}
void CKtView::Play(const yt::VFormat& v, const yt::VFormat& a, const Str& ua, int startMs)
{
    iVolKeys->Start();                                  // the last program that registers gets the keys
    iPlayer->SetVolume(iVol);
    iPlayer->Play(v, a, ua, startMs);
}
void CKtView::PlayLive(const yt::VFormat& v, const yt::VFormat& a, const Str& hls, const Str& ua, int maxH)
{
    iVolKeys->Start();
    iPlayer->SetVolume(iVol);
    iPlayer->PlayLive(v, a, hls, ua, maxH);
}
void CKtView::Volume(int step)
{
    iVol += step;
    if (iVol < 0) iVol = 0;
    if (iVol > 10) iVol = 10;
    iPlayer->SetVolume(iVol);
}
void CKtView::AskText(const Str& title, const Str& initial)
{
    ToDes(title, iAskTitle);
    ToDes(initial, iAskText);
    iAsk->CallBack();                                   // after this key event is finished
}
TInt CKtView::AskCb(TAny* a) { ((CKtView*)a)->AskNow(); return 0; }
void CKtView::AskNow()
{
    TBuf<160> t(iAskText);
    TInt ok = 0;
    iInDialog = ETrue;
    CAknTextQueryDialog* d = NULL;
    TRAPD(e, {
        d = CAknTextQueryDialog::NewL(t);
        d->SetMaxLength(128);
        d->SetPromptL(iAskTitle);
        ok = d->ExecuteLD(R_KT_QUERY);
    });
    if (e) LogF("query dialog: %d", e);
    iInDialog = EFalse;
    iUi->TextEntered(ok != 0 && e == KErrNone, FromDes(t));
    iUi->Foreground(true);
    Show();
}
void CKtView::SaveSettings(const Str& text)
{
    TFileName path(StorageDataDir());
    RFs& fs = iCoeEnv->FsSession();
    fs.MkDirAll(path);
    path.Append(KSettingsName);
    RFile f;
    if (f.Replace(fs, path, EFileWrite) != KErrNone) return;
    f.Write(Ptr(text));
    f.Close();
}
Str CKtView::ReadCookie()
{
    // also the names a browser add-on or a hidden ".txt" ending makes
    static const char* const names[] = { "cookie.txt", "cookies.txt", "cookie.txt.txt", "cookies.txt.txt" };
    RFs& fs = iCoeEnv->FsSession();
    Str c;
    iCookie = 0;
    for (TInt i = 0; i < 4 && c.empty(); i++) {
        TBuf<64> n; n.Copy(TPtrC8((const TUint8*)names[i])); n.Insert(0, KCookieDir);
        TFileName p;
        if (!StorageFindUserFile(fs, n, p)) continue;
        iCookie = 1;
        c = auth::ReadCookieFile(fs, p);
        LogF("sign-in: %s %s", names[i], c.empty() ? "found, no sign-in in it" : "found");
    }
    if (!c.empty()) iCookie = 2;
    else if (!iCookie) LogLine("sign-in: no cookie file");
    return c;
}
void CKtView::MobileData(bool aOn) { iNet->SetMobile(aOn); }
Str CKtView::CookiePath() { TFileName p; StoragePath(KCookieNoDrive, p); return FromDes(p); }
long CKtView::Now()
{
    TTime t;
    t.UniversalTime();
    TTime e(TDateTime(1970, EJanuary, 0, 0, 0, 0, 0));
    TTimeIntervalSeconds s;
    return t.SecondsFrom(e, s) == KErrNone ? (long)s.Int() : 0;
}
void CKtView::Exit() { iExit->CallBack(); }
TInt CKtView::ExitCb(TAny*) { ((CAknAppUi*)CEikonEnv::Static()->EikAppUi())->ProcessCommandL(EEikCmdExit); return 0; }

// ------------------------------------------------------------------ application
class CKtAppUi : public CAknAppUi
{
public:
    void ConstructL()
    {
        BaseConstructL(EAknEnableSkin | ENoScreenFurniture);
        iView = new (ELeave) CKtView;
        iView->ConstructL();
        AddToStackL(iView);
    }
    ~CKtAppUi() { if (iView) { RemoveFromStack(iView); delete iView; } }
    void HandleCommandL(TInt aCmd)
    {
        if (aCmd == EEikCmdExit || aCmd == EAknCmdExit) Exit();
        else if (aCmd == EAknSoftkeyOptions || aCmd == EAknSoftkeyLeft0()) iView->Command(kt::KMenu);
        else if (aCmd == EAknSoftkeyBack || aCmd == EAknSoftkeyExit) iView->Command(kt::KBack);
    }
    void HandleForegroundEventL(TBool aFore) { CAknAppUi::HandleForegroundEventL(aFore); if (iView) iView->Foreground(aFore); }
    void HandleResourceChangeL(TInt aType) { CAknAppUi::HandleResourceChangeL(aType); if (iView) iView->HandleResourceChange(aType); }
private:
    static TInt EAknSoftkeyLeft0() { return EAknSoftkeySelect; }
    CKtView* iView;
};
class CKtDocument : public CAknDocument
{
public:
    CKtDocument(CEikApplication& a) : CAknDocument(a) {}
    CEikAppUi* CreateAppUiL() { return new (ELeave) CKtAppUi; }
};
class CKtApplication : public CAknApplication
{
    CApaDocument* CreateDocumentL() { return new (ELeave) CKtDocument(*this); }
    TUid AppDllUid() const { return KUidKeyTube; }
};
static CApaApplication* NewApplication() { return new CKtApplication; }
GLDEF_C TInt E32Main() { return EikStart::RunApplication(NewApplication); }
