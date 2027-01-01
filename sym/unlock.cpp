#include "unlock.h"
#include "net.h"
#include "log.h"
#include "storage.h"
#include "nfind.h"
#include "../js/ktjs.h"
#include <hal.h>

// 80 KB is the most Symbian allows for any thread (more: KErrTooBig). The engine needs less than
// 32 KB of it for YouTube's script.
const TInt KJsStack = 0x14000, KJsHeapMax = 0x2400000;       // 80 KB, 36 MB
const TInt KBinMagic = 0x3254424B;                          // "KBT2": change when the engine changes

extern "C" void* ktjs_hook_alloc(unsigned int n) { return User::Alloc((TInt)n); }   // the thread's own heap
extern "C" void ktjs_hook_free(void* p) { User::Free(p); }
extern "C" int ktjs_hook_stop(void) { return 0; }
extern "C" long ktjs_hook_now(void)
{
    TTime t; t.UniversalTime();
    TTimeIntervalSeconds s;
    return t.SecondsFrom(TTime(TDateTime(1970, EJanuary, 0, 0, 0, 0, 0)), s) == KErrNone ? (long)s.Int() : 0;
}
extern "C" void ktjs_hook_die(void) { User::Exit(KErrGeneral); }

static TPtrC8 P8(const yt::Str& s) { return TPtrC8((const TUint8*)s.data(), s.size()); }
static yt::Str S8(const TDesC8& d) { return yt::Str((const char*)d.Ptr(), d.Length()); }
static yt::Str NumS(TInt n) { TBuf8<16> b; b.Num(n); return S8(b); }

CUnlock::~CUnlock()
{
    if (iReq) iNet->Cancel(iReq);
    if (iRunning) {
        TRequestStatus st;
        iThr.Logon(st);
        iThr.Kill(0);
        User::WaitForRequest(st);
        iThr.Close();
    }
}
void CUnlock::Path(TDes& aOut, const char* aExt)
{
    aOut.Copy(StorageDataDir());
    aOut.Append(_L("player\\"));
    TBuf<32> t; t.Copy(P8(iId).Left(16)); aOut.Append(t);
    t.Copy(TPtrC8((const TUint8*)aExt)); aOut.Append(t);
}
TBool CUnlock::Same() const
{
    if ((TInt)iW.size() != iCount) return EFalse;
    for (TInt i = 0; i < iCount; i++) if (P8(iW[i]) != iIn[i]) return EFalse;
    return ETrue;
}
void CUnlock::TakeIn() { iCount = iW.size(); for (TInt i = 0; i < iCount; i++) iIn[i].Copy(P8(iW[i])); }
void CUnlock::Give(yt::Vec<yt::Str>& aOut) const { aOut.clear(); for (TInt i = 0; i < iCount; i++) aOut.push_back(S8(iOut[i])); }
void CUnlock::Start(const yt::Str& aPlayer, const yt::Vec<yt::Str>& aIn)
{
    iWantId = aPlayer; iW = aIn;
    iWanted = ETrue; iTriedNew = EFalse;
    iState = 0; iText = "Unlocking the video";
    if (!iRunning && !iReq) Next();                         // else it follows when the present work is done
}
// begins the wanted job: with the saved form if there is one, else with a download
void CUnlock::Next()
{
    iId = iWantId;
    if (iId.size() != 8 || iW.size() > KMax) { iState = -1; iText = "strange player name"; return; }
    for (size_t i = 0; i < iW.size(); i++) if (iW[i].size() > KLen - 2) { iState = -1; iText = "strange link"; return; }
    Path(iBin, ".bin");
    Path(iJs, ".js");
    TakeIn();
    RFs fs;
    TEntry e;
    TBool have = EFalse, script = EFalse;
    if (fs.Connect() == KErrNone) {
        fs.MkDirAll(iBin);
        have = fs.Entry(iBin, e) == KErrNone && e.iSize > 1000;
        script = !have && fs.Entry(iJs, e) == KErrNone && e.iSize > 100000;
        if (!have && !script) {                             // older players are not needed any more
            CFileMan* m = NULL;
            TRAPD(err, m = CFileMan::NewL(fs));
            if (err == KErrNone) { TFileName all(StorageDataDir()); all.Append(_L("player\\*.*")); m->Delete(all); delete m; }
        }
        fs.Close();
    }
    if (have || script) { Launch(); return; }
    yt::Str url = "https://www.youtube.com/s/player/" + iId + "/player_ias_tcl.vflset/en_US/base.js";
    TBuf<128> part(iJs); part.Append(_L("p"));              // renamed when complete
    iT0 = User::NTickCount();
    iReq = iNet->GetToFile(P8(url), _L8("User-Agent: Mozilla/5.0 (X11; Linux x86_64; rv:128.0) Gecko/20100101 Firefox/128.0\r\nAccept-Encoding: gzip"), part, EFalse, KNetPrioUser);
    if (iReq <= 0) { iState = -1; iText = "download error " + NumS(iReq); iReq = 0; return; }
    iText = "Getting YouTube's player";
}
TBool CUnlock::NetDone(TInt aId, TInt aErr, TInt aHttp)
{
    if (!iReq || aId != iReq) return EFalse;
    iReq = 0;
    TInt size = 0;
    RFs fs;
    TInt e = aErr;
    if (e == KErrNone && (e = fs.Connect()) == KErrNone) {
        TBuf<128> part(iJs); part.Append(_L("p"));
        TEntry en;
        if ((e = fs.Entry(part, en)) == KErrNone) { size = en.iSize; fs.Delete(iJs); e = fs.Rename(part, iJs); }
        fs.Close();
    }
    LogF("unlock: player script %d KB in %d ms, error %d http %d", size / 1024, User::NTickCount() - iT0, e, aHttp);
    if (e != KErrNone || size < 100000) { iState = -1; iText = "The player script did not load (" + NumS(e ? e : aHttp) + ")."; return ETrue; }
    if (iWanted && !(iWantId == iId)) { Next(); return ETrue; }
    TakeIn();
    Launch();
    return ETrue;
}
void CUnlock::Launch()
{
    iPhase = 0; iDone = 1; iMem = 0;
    iInfo.Zero(); for (TInt i = 0; i < KMax; i++) iOut[i].Zero();
    iT0 = User::NTickCount();
    TBuf<32> n;
    n.Format(_L("KtJs%x"), (TInt)User::NTickCount());
    TInt ram = 0;
    HAL::Get(HALData::EMemoryRAMFree, ram);
    iStack = KJsStack; iHeapMax = KJsHeapMax;
    TInt e = iThr.Create(n, Main, iStack, 0x10000, iHeapMax, this);
    if (e != KErrNone) {
        LogF("unlock: thread %d, with less", e);
        iStack = 0x10000; iHeapMax = 0x1800000;             // 64 KB, 24 MB
        e = iThr.Create(n, Main, iStack, 0x10000, iHeapMax, this);
    }
    LogF("unlock: start, RAM %d KB, thread %d", ram / 1024, e);
    if (e != KErrNone) { iState = -1; iText = "no memory for the puzzle (" + NumS(e) + ")"; return; }
    iRunning = ETrue;
    iThr.SetPriority(EPriorityLess);
    iSt = KRequestPending;
    iThr.Resume();
}
TInt CUnlock::State(yt::Vec<yt::Str>& aOut, yt::Str& aText)
{
    if (iRunning && iThr.ExitType() != EExitPending) {
        TExitCategoryName c = iThr.ExitCategory();
        TInt type = iThr.ExitType(), why = iThr.ExitReason();
        iThr.Close();
        iRunning = EFalse;
        TInt r = iDone;                                    // 1: it never reached its end
        TBuf8<32> c8; c8.Copy(c);
        LogF("unlock: %S", &iInfo);
        LogF("unlock: result %d in %d ms, engine memory %d KB, exit %d %S %d", r, User::NTickCount() - iT0, iMem / 1024, type, &c8, why);
        if (iWanted && !(iWantId == iId)) { Next(); }
        else if (r == 0) {
            if (iWanted && !Same()) Next();       // another film meanwhile
            else iState = 1;
        } else {
            iState = -1;
            iText = r == 1 ? "The puzzle engine stopped (" + S8(c8) + " " + NumS(why) + ")." : "Puzzle: " + S8(iInfo.Right(120));
            RFs fs;
            if (fs.Connect() == KErrNone) {                 // a bad saved file must not stay
                TEntry e;
                TBool had = fs.Entry(iBin, e) == KErrNone;
                fs.Delete(iBin);
                if (had || r <= -3) fs.Delete(iJs);          // short of memory: the script itself is good, no new download
                fs.Close();
                if (had && iWanted && !iTriedNew) { iTriedNew = ETrue; iState = 0; Next(); }
            }
        }
    }
    if (iState == 0) {
        if (iRunning) aText = iPhase == 0 ? yt::Str("Unlocking the video") : "Preparing YouTube's player " + NumS(iPhase) + "%";
        else aText = iText;
        return 0;
    }
    if (iState == 1) { Give(aOut); return 1; }
    aText = iText;
    return -1;
}

// ------------------------------------------------------------------ the thread
TInt CUnlock::Main(TAny* a)
{
    CTrapCleanup* c = CTrapCleanup::New();
    CUnlock* self = (CUnlock*)a;
    self->iDone = self->Work();
    delete c;
    return KErrNone;
}
TInt CUnlock::Work()
{
    RFs fs;
    TInt e = fs.Connect();
    if (e != KErrNone) { iInfo.Format(_L8("files %d"), e); return -1; }
    TEntry en;
    e = fs.Entry(iBin, en) == KErrNone ? FromSaved(fs, iBin) : FromScript(fs, iJs, iBin);
    fs.Close();
    return e;
}
static TInt ReadAll(RFs& aFs, const TDesC& aName, TUint8*& aBuf, TInt& aLen)
{
    RFile f;
    TInt e = f.Open(aFs, aName, EFileRead | EFileShareAny);
    if (e != KErrNone) return e;
    f.Size(aLen);
    aBuf = (TUint8*)User::Alloc(aLen + 1);
    if (!aBuf) { f.Close(); return KErrNoMemory; }
    TPtr8 p(aBuf, aLen);
    e = f.Read(p);
    if (e == KErrNone && p.Length() != aLen) e = KErrEof;
    aBuf[aLen] = 0;
    f.Close();
    return e;
}
TInt CUnlock::Solve(KtJs* k)
{
    for (TInt i = 0; i < iCount; i++) {
        TBuf8<KLen>& o = iOut[i];
        TInt same = 0;
        while (same < i && iIn[same] != iIn[i]) same++;
        if (same < i) { o = iOut[same]; continue; }
        iIn[i].Append(TChar(0));
        char out[KLen];
        TInt r = ktjs_n(k, (const char*)iIn[i].Ptr(), out, sizeof out);
        iIn[i].SetLength(iIn[i].Length() - 1);
        iMem = ktjs_memory(k);
        if (r) { iInfo.Append(TPtrC8((const TUint8*)ktjs_error(k)).Left(150)); return -3; }
        TPtrC8 t((const TUint8*)out);
        TInt sp = t.Locate(' ');                           // more than one answer: the first
        if (sp > 0) { iInfo.Append(_L8("; several answers")); t.Set(t.Left(sp)); }
        o.Copy(t);
    }
    return 0;
}
TInt CUnlock::FromSaved(RFs& aFs, const TDesC& aName)
{
    TUint8* b = NULL; TInt n = 0;
    TInt e = ReadAll(aFs, aName, b, n);
    if (e != KErrNone) { iInfo.Format(_L8("saved file %d"), e); return -1; }
    if (n < 12 || *(TInt*)b != KBinMagic) { iInfo.Copy(_L8("old saved file")); return -1; }
    KtJs* k = ktjs_open(iHeapMax - n - 0x100000, iStack - 0x5000);
    if (!k) { iInfo.Copy(_L8("engine: no memory")); return -1; }
    TInt at = 4, count = 0;
    for (;;) {
        if (at + 4 > n) { iInfo.Copy(_L8("saved file is cut")); return -1; }
        TInt len = *(TInt*)(b + at); at += 4;
        if (!len) break;
        if (len < 0 || len > n - at) { iInfo.Copy(_L8("saved file is damaged")); return -1; }
        if (ktjs_run_saved(k, b + at, len) < -1) { iMem = ktjs_memory(k); iInfo.Copy(TPtrC8((const TUint8*)ktjs_error(k)).Left(150)); return -2; }
        at += (len + 3) & ~3; count++;
    }
    iInfo.Format(_L8("saved player, %d pieces; "), count);
    return Solve(k);                                        // the heap goes with the thread
}
TInt CUnlock::FromScript(RFs& aFs, const TDesC& aName, const TDesC& aSaved)
{
    iPhase = 1;
    TUint8* b = NULL; TInt n = 0;
    TInt e = ReadAll(aFs, aName, b, n);
    if (e != KErrNone) { iInfo.Format(_L8("script file %d"), e); return -1; }
    iPhase = 5;
    yt::JsPieces* ps = new yt::JsPieces;
    yt::Str err, info;
    TUint32 t = User::NTickCount();
    if (!ps || !ps->Open((char*)b, n, err, info)) { iInfo.Append(P8(info).Left(150)); iInfo.Append(_L8("; ")); iInfo.Append(P8(err).Left(90)); return -4; }
    iInfo.Copy(P8(info).Left(150));
    iInfo.AppendFormat(_L8("; read %d ms; "), User::NTickCount() - t);
    iPhase = 25;
    KtJs* k = ktjs_open(iHeapMax - n - 0x200000, iStack - 0x5000);
    if (!k) { iInfo.Append(_L8("engine: no memory")); return -1; }
    RFile f;
    TBuf<128> tmp(aSaved); tmp.Append(_L("p"));
    TBool save = f.Replace(aFs, tmp, EFileWrite) == KErrNone;
    if (save) f.Write(TPtrC8((const TUint8*)&KBinMagic, 4));
    yt::Str* piece = new yt::Str;
    TInt done = 0, bad = 0, pieces = 0;
    while (piece && ps->Next(*piece)) {
        const unsigned char* d = NULL; unsigned int len = 0;
        TInt r = ktjs_run(k, piece->c_str(), piece->size(), save ? &d : NULL, &len);
        iMem = ktjs_memory(k);
        if (r) { if (!bad++) { iInfo.Append(_L8("piece ")); iInfo.AppendNum(pieces); iInfo.Append(' '); iInfo.Append(TPtrC8((const TUint8*)ktjs_error(k)).Left(60)); iInfo.Append(_L8("; ")); } }
        if (r < -1) { if (save) { f.Close(); aFs.Delete(tmp); } return -2; }
        if (save) {
            TInt pad = 0, l = len;
            if (f.Write(TPtrC8((const TUint8*)&l, 4)) != KErrNone || f.Write(TPtrC8(d, l)) != KErrNone || f.Write(TPtrC8((const TUint8*)&pad, (4 - (l & 3)) & 3)) != KErrNone) { f.Close(); aFs.Delete(tmp); save = EFalse; }
        }
        pieces++;
        done += piece->size();
        TInt pc = 25 + (TInt)(70.0 * done / n);
        iPhase = pc > 95 ? 95 : pc;
    }
    if (save) { TInt z = 0; e = f.Write(TPtrC8((const TUint8*)&z, 4)); f.Close(); if (e != KErrNone) save = EFalse; }
    e = Solve(k);
    if (e == 0 && save) { aFs.Delete(aSaved); if (aFs.Rename(tmp, aSaved) == KErrNone) aFs.Delete(aName); }
    else aFs.Delete(tmp);
    iInfo.AppendFormat(_L8("; %d pieces, %d with errors"), pieces, bad);
    return e;
}
