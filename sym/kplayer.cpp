// kplayer: see kplayer.h
#include "kplayer.h"
#include "log.h"
#include <hal.h>

extern "C" void* e72_hook_alloc(unsigned int n) { return User::Alloc((TInt)n); }
extern "C" void e72_hook_free(void* p) { User::Free(p); }

const TInt KMaxPicW = 320, KMaxPicH = 240;
const TInt KAheadMs = 75000;            // fetch this far ahead
const TInt KMaxQueuedBytes = 5 * 1024 * 1024;
const TInt KStartMs = 2500;             // sound and picture needed before (re)starting
const TInt KRestartMs = 6000;           // after it ran dry: one longer wait is better than many short ones
const TInt KPad = 64;                   // the decoders read a little past the data

class TMemSource : public yt::Mp4Source
{
public:
    const TUint8* iP; TInt iN;
    TMemSource(const TUint8* aP, TInt aN) : iP(aP), iN(aN) {}
    yt::U64 Size() { return (yt::U64)iN; }
    bool ReadAt(yt::U64 pos, void* buf, size_t len)
    {
        if (pos + len > (yt::U64)iN) return false;
        Mem::Copy(buf, iP + (TInt)pos, (TInt)len);
        return true;
    }
};

static TInt Be32(const yt::Str& s, size_t p)
{
    return ((TUint8)s[p] << 24) | ((TUint8)s[p + 1] << 16) | ((TUint8)s[p + 2] << 8) | (TUint8)s[p + 3];
}

CKPlayer* CKPlayer::NewL(MKPlayerObserver& aObs, TBool a32)
{
    CKPlayer* p = new (ELeave) CKPlayer(aObs, a32);
    CleanupStack::PushL(p);
    p->ConstructL();
    CleanupStack::Pop();
    return p;
}

CKPlayer::CKPlayer(MKPlayerObserver& aObs, TBool a32) : iObs(aObs), i32(a32) { iState = kt::PNone; iVol = 6; }

void CKPlayer::ConstructL()
{
    User::LeaveIfError(iLock.CreateLocal());
    iLockOk = ETrue;
    iBmp = new (ELeave) CFbsBitmap;
}

CKPlayer::~CKPlayer()
{
    Stop();
    delete iBmp;
    for (TInt i = 0; i < KPics; i++) User::Free(iPics[i].iBuf);
    for (TInt i = 0; i < KBufs; i++) User::Free(iPcm[i]);
    iV.iQ.Close(); iA.iQ.Close();
    if (iLockOk) iLock.Close();
}

// ------------------------------------------------------------------ control (UI thread)
void CKPlayer::Play(const yt::VFormat& aV, const yt::VFormat& aA, const yt::Str& aUa, TInt aStartMs)
{
    Stop();
    iV.iUrl = aV.url; iA.iUrl = aA.url;
    iW = aV.width; iH = aV.height;
    iDurMs = (TInt)(aA.durationMs ? aA.durationMs : aV.durationMs);
    iSeekMs = aStartMs;
    LogF("play: %dx%d %dfps itag %d + itag %d, %d s, from %d ms", aV.width, aV.height, aV.fps, aV.itag, aA.itag, iDurMs / 1000, aStartMs);
    if (!Begin(aUa)) return;
    // The first request brings the head and, for a film from its start, the first seconds as well: each
    // request may cost a new connection, and that alone takes the phone a second or more.
    iV.iHeadLen = iA.iHeadLen = 24 * 1024;
    if (aStartMs < 3000) {
        iA.iHeadLen = 190 * 1024;
        iV.iHeadLen += Min((TInt)(aV.bitrate > 0 ? aV.bitrate / 8 * 6 : 90 * 1024), 230 * 1024);
    }
    AskHead(iA);
    AskHead(iV);
}

TBool CKPlayer::Begin(const yt::Str& aUa)
{
    iUa = aUa;
    iState = kt::PLoading;
    iErr = 0; iErrText = "";
    iRanDry = EFalse;
    iPaused = 0; iEnded = 0; iHold = 1; iGen++; iVolSet = ETrue;
    iLate = iDropped = iDecoded = iLevel = iJumps = iDecIn = iDecMs = iBlitMs = 0;
    iShownN = iScrMs = 0; iStillMax = iStillN = iUnder = 0; iStillGen = -1;
    iHalf = iRateMode == 2; iLost = iLostN = 0; iLostTick = iGoTick = User::NTickCount();
    for (TInt i = 0; i < KPics; i++) {
        if (!iPics[i].iBuf) iPics[i].iBuf = (TUint8*)User::Alloc(KMaxPicW * KMaxPicH * (i32 ? 4 : 2));
        if (!iPics[i].iBuf && i < 3) { Fail(KErrNoMemory, "Not enough memory. Close other apps."); return EFalse; }
        iPics[i].iFull = EFalse;
    }
    for (TInt i = 0; i < KBufs; i++) {
        if (!iPcm[i]) iPcm[i] = (TUint8*)User::Alloc(KFramesPerBuf * 2048 * 4);
        if (!iPcm[i]) { Fail(KErrNoMemory, "Not enough memory. Close other apps."); return EFalse; }
    }
    return ETrue;
}

void CKPlayer::Fail(TInt aErr, const char* aText)
{
    LogF("play: failed %d %s", aErr, aText);
    iErr = aErr; iErrText = aText;
    iState = kt::PError;
    iHold = 1;
}

void CKPlayer::ClearQ(TStream& s)
{
    iLock.Wait();
    for (TInt i = 0; i < s.iQ.Count(); i++) delete s.iQ[i];
    s.iQ.Reset();
    s.iTakenEndMs = 0;
    s.iHeldS = s.iHeldE = 0;
    iLock.Signal();
}

void CKPlayer::Stop()
{
    if (iNet) { if (iV.iReq) iNet->Cancel(iV.iReq); if (iA.iReq) iNet->Cancel(iA.iReq); if (iListReq) iNet->Cancel(iListReq); }
    iV.iReq = iA.iReq = iListReq = 0;
    StopThreads();
    if (iLockOk) { ClearQ(iV); ClearQ(iA); }
    if (iVDec) { e72v_close(iVDec); iVDec = NULL; }
    if (iADec) { e72a_close(iADec); iADec = NULL; }
    if (iState != kt::PNone && iDecoded) LogF("play: stop, %d pictures, %d late ones dropped, level %d", iDecoded, iDropped, iLevel);
    TStream* s[2] = { &iV, &iA };
    for (TInt i = 0; i < 2; i++) {
        s[i]->iReady = EFalse; s[i]->iNext = 0; s[i]->iTries = 0; s[i]->iHead = ""; s[i]->iPart = ""; s[i]->iPartAt = 0; iLostAt = 0;
        s[i]->iIndex = yt::Mp4Index(); s[i]->iTrack = yt::Mp4Track();
        s[i]->iOffOk = EFalse; s[i]->iEnd = 0;
        s[i]->iMoved = s[i]->iStalls = 0; s[i]->iUrl0 = "";
    }
    iLive = 0; iLiveEnd = iProbe = EFalse; iPieces = 0;
    iHls = ""; iHlsList = ""; iList = yt::HlsList();
    iRetryAt = 0;
    iShown = TSize(0, 0);
    iState = kt::PNone;
}

void CKPlayer::Pause(TBool aOn)
{
    if (iLive && !aOn && iPaused && User::NTickCount() - iPauseTick > 25000) {   // the channel went on meanwhile: join it again
        yt::VFormat v = iLvV, a = iLvA; yt::Str h = iHls, ua = iUa;
        PlayLive(v, a, h, ua, iLvMaxH);
        return;
    }
    if (!aOn != !iPaused) LogF("play: %s at %d ms", aOn ? "pause" : "go on", ClockMs());
    if (aOn) iStillGen = -1;
    if (aOn && !iPaused) iPauseTick = User::NTickCount();
    if (!aOn && iPaused) iGoneOn = User::NTickCount();       // the sound needs half a second to begin again: no fault
    iPaused = aOn;
    if (iState == kt::PPlaying || iState == kt::PPaused || iState == kt::PBuffering)
        iState = aOn ? kt::PPaused : iHold ? kt::PBuffering : kt::PPlaying;
}

void CKPlayer::Seek(TInt aMs)
{
    if (iLive) return;
    if (!iV.iReady || !iA.iReady || iState == kt::PError) { iSeekMs = aMs; return; }
    if (aMs < 0) aMs = 0;
    if (iDurMs && aMs > iDurMs - 1000) aMs = iDurMs > 1000 ? iDurMs - 1000 : 0;
    TStream* s[2] = { &iV, &iA };
    iHold = 1; iRanDry = EFalse;
    TBool far[2];
    iLock.Wait();
    iGen++;
    iSeekMs = aMs;
    iEnded = 0;
    iClockMs = aMs; iClockRun = 0; iClockGen = iGen;
    for (TInt i = 0; i < 2; i++) {
        TStream& t = *s[i];
        // what is here without a hole: the piece being decoded, then the queue
        TInt n = t.iQ.Count();
        TInt from = t.iHeldE ? t.iHeldS : n ? t.iQ[0]->iStartMs : 0, to = n ? t.iQ[n - 1]->iEndMs : t.iHeldE;
        far[i] = !(aMs >= from && aMs < to);
        if (far[i]) continue;
        while (t.iQ.Count() && t.iQ[0]->iEndMs <= aMs) { delete t.iQ[0]; t.iQ.Remove(0); }
        for (TInt k = 0; k < t.iQ.Count(); k++) t.iQ[k]->iGen = iGen;
    }
    iLock.Signal();
    for (TInt i = 0; i < 2; i++) {
        s[i]->iTries = 0;
        if (!far[i]) continue;
        if (s[i]->iReq) { iNet->Cancel(s[i]->iReq); s[i]->iReq = 0; }
        ClearQ(*s[i]);
        s[i]->iNext = (TInt)s[i]->iIndex.Find((yt::U64)aMs);
    }
    iPaused = 0;
    iState = kt::PBuffering;
    // several quick jumps: only the last one is fetched (each given-up request costs a new connection)
    if (far[0] || far[1]) { iRetryAt = (TInt)(User::NTickCount() + 250); if (!iRetryAt) iRetryAt = 1; }
    else Fetch();
}

// Only the sound: nothing of the picture is fetched or decoded. Back again: the picture joins at the
// piece that begins a little after the present place, the sound goes on without a break.
void CKPlayer::SoundOnly(TBool aOn)
{
    if (aOn == iOnly) return;
    iOnly = aOn;
    if (iState == kt::PNone || iState == kt::PError || iLive == 2) return;     // HLS: both are in one piece anyway
    if (iV.iReq && (iV.iReady || iLive)) { iNet->Cancel(iV.iReq); iV.iReq = 0; }
    if (!iV.iReady || !iA.iReady) return;
    ClearQ(iV);
    iV.iTries = 0;
    if (!aOn) {
        if (iLive) { iLock.Wait(); iV.iNext = iA.iNext - iA.iQ.Count(); iLock.Signal(); iV.iEnd = 0; }     // an older piece than its last one: no jump in the times
        else iV.iNext = (TInt)iV.iIndex.Find((yt::U64)(ClockMs() + 1500));
        Fetch();
    }
}

void CKPlayer::SetPictureSize(TInt aW, TInt aH)
{
    if (aW > KMaxPicW) { aH = aH * KMaxPicW / aW; aW = KMaxPicW; }
    if (aH > KMaxPicH) { aW = aW * KMaxPicH / aH; aH = KMaxPicH; }
    if (aW && aW != iPicW) iGoTick = User::NTickCount();
    iPicW = aW; iPicH = aH;
}

TInt CKPlayer::BufferedEnd(TStream& s)          // film time up to which this stream is here
{
    iLock.Wait();
    TInt e = s.iQ.Count() ? s.iQ[s.iQ.Count() - 1]->iEndMs : s.iTakenEndMs;
    iLock.Signal();
    return e;
}

void CKPlayer::Get(kt::PlayInfo& o)
{
    o.state = iState;
    o.posMs = iV.iReady ? ClockMs() : iSeekMs;
    o.durMs = iDurMs;
    TInt a = BufferedEnd(iA), v = BufferedEnd(iV);
    o.bufMs = a < v || iOnly ? a : v;
    o.live = iLive != 0;
    o.w = iW; o.h = iH;
    o.err = iErr; o.text = iErrText;
}

// ------------------------------------------------------------------ fetching (UI thread)
TInt CKPlayer::Ask(TStream& s, TInt aFrom, TInt aTo, TInt aPrio)
{
    yt::Str url = s.iUrl;
    TBuf8<48> r;
    yt::Str h = "User-Agent: " + iUa;
    if (iByHeader) { r.Format(_L8("\r\nRange: bytes=%d-%d"), aFrom, aTo); h.append((const char*)r.Ptr(), r.Length()); }
    else { r.Format(_L8("&range=%d-%d"), aFrom, aTo); url.append((const char*)r.Ptr(), r.Length()); }
    s.iBytes = aTo - aFrom + 1;
    s.iFrom = aFrom;
    TPtrC8 u((const TUint8*)url.data(), url.size()), hd((const TUint8*)h.data(), h.size());
    s.iReq = iNet->Get(u, hd, aPrio, StallSecs(s));
    s.iPrio = aPrio;
    if (s.iReq < 0) { LogF("play: request refused %d", s.iReq); s.iReq = 0; }
    return s.iReq;
}

void CKPlayer::AskHead(TStream& s)
{
    TInt have = s.iPartAt == 0 && (TInt)s.iPart.size() < s.iHeadLen ? (TInt)s.iPart.size() : 0;
    if (!have) s.iPart = "";
    Ask(s, have, s.iHeadLen - 1, KNetPrioPlayback);
}

// The network went away in the middle of a film (Wi-Fi lost). What is stored plays on; meanwhile ask again and again, the
// phone's connection is started anew each time. ETrue: dealt with. EFalse: not that kind of error, or it took too long.
const TUint KLostMs = 120 * 1000;
TBool CKPlayer::Lost(TInt aErr, TInt aHttp, TInt aBytes)
{
    TUint32 now = User::NTickCount();
    if (!aErr) {
        if (iLostAt && now - iLostAt > 1500) LogF("play: the network is back after %d s", (TInt)(now - iLostAt) / 1000);
        iLostAt = 0;
        return EFalse;
    }
    if (!iThreads || aHttp >= 400) return EFalse;
    if (aErr != KNetErrStalled && aErr != KNetErrIo && aErr != KNetErrTimeout && aErr != KNetErrShort && aErr != KNetErrDns && aErr != KNetErrConnect && aErr != KNetErrTls && aErr != KNetErrNone) return EFalse;
    TInt a = BufferedEnd(iA), v = BufferedEnd(iV), left = (a < v || iOnly ? a : v) - ClockMs();
    if (!iLostAt || aBytes > 0) {
        if (!iLostAt) LogF("play: the network is away (%d), %d ms are stored", aErr, left);
        iLostAt = now ? now : 1;
    }
    TUint away = now - iLostAt;
    if (away > KLostMs && left < 500 && !iPaused) return EFalse;
    if (iNet->Offline()) iNet->RetryNow();
    iRetryAt = (TInt)(now + (away < 15000 ? 1000 : away < KLostMs ? 3000 : 10000));
    if (!iRetryAt) iRetryAt = 1;
    return ETrue;
}

// A download broke off: what came of the unfinished fragment is kept, the next request asks only for the rest.
void CKPlayer::Keep(TStream& s, const TDesC8& aBody, TInt aFrom, TBool aHead)
{
    s.iPart = "";
    TInt left = aBody.Length() - aFrom, most = s.iReady ? (AtEnd(s) ? 0 : (TInt)s.iIndex.refs[s.iNext].size) : s.iHeadLen;
    if (left <= 0 || (left >= most && !aHead)) return;
    s.iPart = yt::Str((const char*)aBody.Ptr() + aFrom, left);
    s.iPartAt = s.iReady ? (TInt)s.iIndex.refs[s.iNext].offset : 0;
}

// While enough film is here its pieces wait in line with the page's own requests (details, Up next);
// before, they always went first and the page stayed empty for the first minute.
const TInt KSafeMs = 9000, KShortMs = 4000;

// A piece asked for while there was plenty gets urgent when the store sinks. It keeps its place and its bytes: before, it was
// overtaken by newer pieces of the other stream, or cancelled and started again.
void CKPlayer::Urge(TStream& s, TInt aLeft)
{
    if (!s.iReq || s.iPrio != KNetPrioPrefetch || aLeft > KSafeMs) return;
    s.iPrio = KNetPrioPlayback;
    iNet->SetPrio(s.iReq, s.iPrio);
}

void CKPlayer::AskNext(TStream& s, TInt aAheadMs)
{
    Urge(s, aAheadMs);
    if (s.iReq && s.iReady && s.iBig && aAheadMs < KShortMs) {      // too much at once for now: use what came, then ask for less
        s.iBig = EFalse;
        if (!iNet->Cut(s.iReq)) { iNet->Cancel(s.iReq); s.iReq = 0; }
    }
    if (s.iReq || !s.iReady || AtEnd(s)) return;
    // Several fragments in one request: the setup of a request takes longer than the data of a small
    // fragment. Little when film is short (it can only be used when all of it is here), more when there is time.
    const yt::Mp4IndexRef& r = s.iIndex.refs[s.iNext];
    TInt maxMs = aAheadMs < KShortMs ? 8000 : 30000, maxBytes = aAheadMs < KShortMs ? 140 * 1024 : 400 * 1024;
    TInt n = 1, bytes = (TInt)r.size, total = s.iIndex.refs.size();
    TInt ms = (TInt)((yt::U64)r.duration * 1000 / s.iIndex.timescale);
    while (s.iNext + n < total) {
        const yt::Mp4IndexRef& q = s.iIndex.refs[s.iNext + n];
        TInt m = (TInt)((yt::U64)q.duration * 1000 / s.iIndex.timescale);
        if (ms + m > maxMs || bytes + (TInt)q.size > maxBytes || q.offset != r.offset + bytes) break;
        ms += m; bytes += (TInt)q.size; n++;
    }
    s.iCount = n;
    s.iBig = n > 1 && aAheadMs >= KShortMs;
    TInt have = s.iPartAt == (TInt)r.offset && (TInt)s.iPart.size() < (TInt)r.size ? (TInt)s.iPart.size() : 0;
    if (!have) s.iPart = "";
    Ask(s, (TInt)r.offset + have, (TInt)r.offset + bytes - 1, aAheadMs > KSafeMs ? KNetPrioPrefetch : KNetPrioPlayback);
}

// YouTube's film servers may close the connection after every answer to an address with &range=. When that
// is so three times in a row, the usual "Range:" header is tried instead, and kept only if it is better.
void CKPlayer::LearnRange(TBool aOk)
{
    if (iByHeader) {
        if (!aOk || (iTrial > 0 && iNet->LastKeep() == 1 && ++iTrial > 3)) { LogF("play: Range header %s, back to &range=", aOk ? "is not better" : "refused"); iByHeader = 0; iTrial = -1; }
        else if (aOk && iTrial > 0 && iNet->LastKeep() == 0) { LogF("play: the connection stays open with a Range header"); iTrial = -1; }
        return;
    }
    if (!aOk || iTrial < 0) return;
    if (iNet->LastKeep() != 1) { iClosed = 0; return; }
    if (++iClosed >= 3) { LogF("play: the server closes each connection, trying a Range header"); iByHeader = 1; iTrial = 1; iClosed = 0; }
}

void CKPlayer::Fetch()
{
    if (iState == kt::PError || iState == kt::PNone || iEnded) return;
    if (iLive) { FetchLive(); return; }
    if (iRetryAt && (TInt)(User::NTickCount() - (TUint32)iRetryAt) < 0) return;
    iRetryAt = 0;
    if (!iV.iReady || !iA.iReady) {
        if (!iA.iReady && !iA.iReq) AskHead(iA);
        if (!iV.iReady && !iV.iReq) AskHead(iV);
        return;
    }
    TInt now = ClockMs(), a = BufferedEnd(iA), v = BufferedEnd(iV);
    if (a < now) a = now;
    if (v < now) v = now;
    TInt bytes = 0;
    iLock.Wait();
    for (TInt i = 0; i < iV.iQ.Count(); i++) bytes += iV.iQ[i]->iLen;
    for (TInt i = 0; i < iA.iQ.Count(); i++) bytes += iA.iQ[i]->iLen;
    iLock.Signal();
    if (bytes > KMaxQueuedBytes) return;
    // the one that has less goes first; sound when they are equal: a missing picture hurts less
    for (TInt k = 0; k < 2; k++) {
        TBool sound = (k == 0) == (a <= v || iOnly);
        if (sound) { if (a - now < KAheadMs && (a <= v + 12000 || iOnly || AtEnd(iV))) AskNext(iA, a - now); }
        else if (!iOnly && v - now < KAheadMs && (v <= a + 12000 || AtEnd(iA))) AskNext(iV, v - now);
    }
}

TBool CKPlayer::NetDone(TInt aId, TInt aErr, TInt aHttp, const TDesC8& aBody)
{
    if (aId && aId == iListReq) { iListReq = 0; ListDone(aErr, aHttp, aBody); return ETrue; }
    TStream* s = aId == iV.iReq ? &iV : aId == iA.iReq ? &iA : NULL;
    if (!s || !aId) return EFalse;
    s->iReq = 0;
    if (iState == kt::PError || iState == kt::PNone) return ETrue;
    LearnServer(*s, aErr, aHttp);
    // this answer goes on where an earlier one broke off
    TBool film = !iLive && (aHttp == 206 || (aHttp == 200 && !iByHeader));
    yt::Str whole;
    TPtrC8 body(aBody.Ptr(), aBody.Length());
    if (film && s->iPart.size() && s->iFrom == s->iPartAt + (TInt)s->iPart.size()) {
        whole = s->iPart;
        whole.append((const char*)aBody.Ptr(), aBody.Length());
        body.Set((const TUint8*)whole.data(), whole.size());
        s->iPart = "";
    }
    // broken off: use the pieces that are complete, keep the begin of the next one
    if (film && body.Length() && (aErr == KNetErrCut || aErr == KNetErrStalled || aErr == KNetErrIo || aErr == KNetErrTimeout || aErr == KNetErrShort)) {
        Keep(*s, body, s->iReady ? GotFrags(*s, body, ETrue) : 0, EFalse);
        LogF("play: %s broke off (%d), %d KB kept", s == &iV ? "picture" : "sound", aErr, aBody.Length() / 1024);
        if (aBody.Length() > 16 * 1024) { s->iStalls = 0; s->iTries = 0; }
    }
    if (aErr == KNetErrCut) { iRetryAt = 0; Fetch(); return ETrue; }
    if (aErr == KNetErrStalled) {
        // no byte for some seconds: ask for the rest at once, on a new connection
        s->iStalls++;
        LogF("play: %s stood still (%d in a row)", s == &iV ? "picture" : "sound", s->iStalls);
        if (!aBody.Length() && s->iStalls % 3 == 0) iNet->Reconnect();      // the phone still shows the connection, but it is dead
        if (iThreads && !Lost(aErr, aHttp, aBody.Length())) { Fail(aErr, "The connection was lost. Press OK to try again."); return ETrue; }
        iRetryAt = 0;
        s->iTries = 0;
        Fetch();
        return ETrue;
    }
    if (!aErr) s->iStalls = 0;
    if (Lost(aErr, aHttp, aBody.Length())) return ETrue;       // the network part logs each failed request
    if (aErr && iLostAt && aHttp < 400) { Fail(aErr, "The connection was lost. Press OK to try again."); return ETrue; }
    if (iLive) { LiveDone(*s, aErr, aHttp, aBody); return ETrue; }
    if (iByHeader && !aErr && aHttp == 200) aErr = -1;         // the whole film instead of the part
    TBool byHeader = iByHeader;
    LearnRange(!aErr || (aHttp != 403 && aHttp != 416 && aHttp != 400 && aHttp != 200));
    if (aErr) {
        if (!(byHeader && !iByHeader)) s->iTries++;
        LogF("play: piece failed %d http %d (try %d)", aErr, aHttp, s->iTries);
        if (aHttp == 403 || aHttp == 404 || aHttp == 410) {
            if (s->iTries >= 4) { Fail(403, "YouTube refused the video data."); return ETrue; }
        } else if (s->iTries >= 6) {
            Fail(aErr, "The connection was lost. Press OK to try again.");
            return ETrue;
        }
        iRetryAt = (TInt)(User::NTickCount() + 700 * s->iTries);
        if (!iRetryAt) iRetryAt = 1;
        return ETrue;
    }
    s->iTries = 0;
    if (!s->iReady) GotHead(*s, body);
    else GotFrags(*s, body, EFalse);
    Fetch();
    return ETrue;
}

void CKPlayer::GotHead(TStream& s, const TDesC8& aBody)
{
    TMemSource src(aBody.Ptr(), aBody.Length());
    yt::Str err;
    if (!yt::Mp4ReadIndex(src, s.iIndex, err) || !s.iIndex.refs.size()) {
        if (aBody.Length() >= s.iHeadLen && s.iHeadLen < 900 * 1024) { Keep(s, aBody, 0, ETrue); s.iHeadLen *= 4; AskHead(s); return; }   // a long film: longer index
        LogF("play: no index (%s), %d bytes", err.c_str(), aBody.Length());
        Fail(KErrCorrupt, "This video has a format that is not supported.");
        return;
    }
    TInt hl = (TInt)s.iIndex.headEnd;
    s.iHead = yt::Str((const char*)aBody.Ptr(), hl);
    TMemSource hs((const TUint8*)s.iHead.data(), hl);
    yt::Mp4ReadFragmented(hs, s.iTrack, err);                   // only the head: no samples, but the codec data
    if (&s == &iV ? !OpenPicture(s.iTrack.stsd) : !OpenSound(s.iTrack.stsd)) return;
    s.iReady = ETrue;
    s.iNext = (TInt)s.iIndex.Find((yt::U64)iSeekMs);
    // fragments that came along with the head
    TInt got = 0;
    while (!AtEnd(s)) {
        const yt::Mp4IndexRef& f = s.iIndex.refs[s.iNext];
        if (f.offset + f.size > (yt::U64)aBody.Length()) break;
        TInt was = s.iNext;
        GotFrag(s, TPtrC8(aBody.Ptr() + (TInt)f.offset, (TInt)f.size));
        if (s.iNext == was) break;
        got++;
    }
    if (!AtEnd(s) && s.iIndex.refs[s.iNext].offset < (yt::U64)aBody.Length()) Keep(s, aBody, (TInt)s.iIndex.refs[s.iNext].offset, EFalse);   // the begin of the next one
    LogF("play: %s head %d KB with %d pieces, to %d ms", &s == &iV ? "picture" : "sound", aBody.Length() / 1024, got, BufferedEnd(s));
    if (iV.iReady && iA.iReady) {
        TInt total = (TInt)iA.iIndex.TotalMs();
        if (total > 0) iDurMs = total;
        Go();
    }
}

void CKPlayer::Go()
{
    iClockMs = iSeekMs; iClockRun = 0; iClockGen = iGen;
    iState = iPaused ? kt::PPaused : kt::PBuffering;
    TInt e = StartThreads();
    if (e != KErrNone) Fail(e, "The player could not start.");
}

TBool CKPlayer::OpenPicture(const yt::Str& d)
{
    size_t p = d.find("avcC");
    TInt n = p == yt::Str::npos || p < 4 ? 0 : Be32(d, p - 4) - 8;
    if (n > 0 && p + 4 + n <= d.size()) iVDec = e72v_open((const TUint8*)d.data() + p + 4, n);
    if (!iVDec) { Fail(KErrNotSupported, "The picture decoder could not start."); return EFalse; }
    return ETrue;
}

TBool CKPlayer::OpenSound(const yt::Str& d)
{
    size_t p = d.find("esds");
    if (p != yt::Str::npos) {
        p += 8;
        while (p + 2 < d.size() && (TUint8)d[p] != 0x05) p++;   // DecoderSpecificInfo
        p++;
        while (p < d.size() && ((TUint8)d[p] & 0x80)) p++;
        TInt n = p < d.size() ? (TUint8)d[p] : 0;
        if (n > 0 && p + 1 + n <= d.size()) iADec = e72a_open((const TUint8*)d.data() + p + 1, n);
    }
    if (!iADec) { Fail(KErrNotSupported, "The sound decoder could not start."); return EFalse; }
    return ETrue;
}

// Some addresses are redirected to another server, each time again: two new connections for every piece.
// So the stream goes on with the address it was sent to, and back to the first one if that is refused.
void CKPlayer::LearnServer(TStream& s, TInt aErr, TInt aHttp)
{
    if (aErr) {
        if (s.iMoved == 1 && (aHttp == 403 || aHttp == 404 || aHttp == 410) && !iLive) { LogF("play: back to the first server"); s.iUrl = s.iUrl0; s.iMoved = 2; }
        return;
    }
    if (s.iMoved) return;
    TPtrC8 u = iNet->LastUrl();
    if (!u.Length()) return;
    yt::Str n((const char*)u.Ptr(), u.Length());
    static const char* const drop[] = { "&range=", "&sq=" };        // belongs to the one request
    for (TInt i = 0; i < 2; i++) {
        size_t p = n.find(drop[i]);
        if (p == yt::Str::npos) continue;
        size_t e = n.find('&', p + 1);
        n = n.substr(0, p) + (e == yt::Str::npos ? yt::Str() : n.substr(e));
    }
    if (n.find('?') == yt::Str::npos || n.find("/videoplayback") == yt::Str::npos) return;
    s.iUrl0 = s.iUrl; s.iUrl = n; s.iMoved = 1;
    size_t a = n.find("//"), b = n.find('/', a + 2);
    LogF("play: %s is sent on to %s", &s == &iV ? "picture" : "sound", n.substr(a + 2, b - a - 2).c_str());
}

// one answer, one or more fragments
TInt CKPlayer::GotFrags(TStream& s, const TDesC8& aBody, TBool aCut)
{
    TInt at = 0, n = s.iCount > 0 ? s.iCount : 1;
    for (TInt i = 0; i < n && !AtEnd(s); i++) {
        TInt size = (TInt)s.iIndex.refs[s.iNext].size, was = s.iNext;
        if (at + size > aBody.Length()) { if (!i && !aCut && aBody.Length()) { s.iTries++; LogF("play: short answer, %d of %d bytes", aBody.Length(), size); iRetryAt = (TInt)User::NTickCount() + 700; } break; }
        GotFrag(s, TPtrC8(aBody.Ptr() + at, size));
        if (s.iNext == was) break;                          // no memory: again later
        at += size;
    }
    return at;
}

void CKPlayer::GotFrag(TStream& s, const TDesC8& aBody)
{
    if (AtEnd(s)) return;
    const yt::Mp4IndexRef& r = s.iIndex.refs[s.iNext];
    TInt hl = s.iHead.size();
    TFrag* f = new TFrag;
    if (f) f->iData = (TUint8*)User::Alloc(hl + aBody.Length() + KPad);
    if (!f || !f->iData) { delete f; LogF("play: no memory for a piece of %d", aBody.Length()); iRetryAt = (TInt)User::NTickCount() + 2000; return; }
    Mem::Copy(f->iData, s.iHead.data(), hl);
    Mem::Copy(f->iData + hl, aBody.Ptr(), aBody.Length());
    Mem::FillZ(f->iData + hl + aBody.Length(), KPad);
    f->iLen = hl + aBody.Length();
    TMemSource src(f->iData, f->iLen);
    yt::Str err;
    if (!yt::Mp4ReadFragmented(src, f->iT, err, r.offset - (yt::U64)hl) || !f->iT.samples.size()) {
        LogF("play: bad piece %d (%s)", s.iNext, err.c_str());
        delete f;
        s.iNext++;
        return;
    }
    f->iStartMs = (TInt)(r.time * 1000 / s.iIndex.timescale);
    f->iEndMs = (TInt)((r.time + r.duration) * 1000 / s.iIndex.timescale);
    f->iGen = iGen;
    s.iNext++;
    iLock.Wait();
    TInt e = s.iQ.Append(f);
    iLock.Signal();
    if (e != KErrNone) delete f;
}

// ------------------------------------------------------------------ live channels (UI thread)
// Two ways. 1: the same separate streams as films have, but cut into numbered pieces (&sq=1234) that are
// complete small files; an answer's X-Head-Seqnum says which is the newest. 2: an HLS list (m3u8) of
// MPEG-TS pieces with picture and sound together. The film time starts at 10 s and only grows.
// It begins LiveBehind() behind the newest piece, so that a gap of the Wi-Fi does not stop it.
const TInt KLiveStartMs = 10000;

void CKPlayer::PlayLive(const yt::VFormat& aV, const yt::VFormat& aA, const yt::Str& aHls, const yt::Str& aUa, TInt aMaxH)
{
    Stop();
    iLvV = aV; iLvA = aA; iHls = aHls; iLvMaxH = aMaxH;
    iV.iUrl = aV.url; iA.iUrl = aA.url;
    iW = aV.width; iH = aV.height;
    iDurMs = 0; iSeekMs = 0;
    LogF("live: pieces %d (%dx%d, itag %d + %d, %d s each), list %d", aV.url.empty() || aA.url.empty() ? 0 : 1, aV.width, aV.height, aV.itag, aA.itag, aA.targetSecs, aHls.empty() ? 0 : 1);
    iLive = 1;
    if (!Begin(aUa)) return;
    StartLive(aV.url.empty() || aA.url.empty() ? 2 : 1);
}

void CKPlayer::StartLive(TInt aKind)
{
    iLive = aKind;
    iRetryAt = 0; iHead = -1; iListTries = 0; iV.iTries = iA.iTries = 0;
    iV.iNext = iA.iNext = -1;
    if (aKind == 1) {
        iPieceMs = iLvA.targetSecs > 0 ? iLvA.targetSecs * 1000 : 5000;
        iProbe = ETrue;                                     // the plain address gives (at least) the newest number
        AskPiece(iA, iA.iUrl);
    } else {
        if (iHls.empty()) { Fail(KErrNotSupported, "This channel has no stream that KeyTube can play."); return; }
        iPieceMs = 5000;
        iHlsList = "";
        iListTick = User::NTickCount() - 60000;
        FetchLive();
    }
}

void CKPlayer::LiveFailed(TInt aHttp, const char* aWhy)
{
    LogF("live: way %d ended: %s, http %d", iLive, aWhy, aHttp);
    if (iLive == 1 && !iHls.empty() && !iThreads) {         // nothing on the screen yet: the other way
        if (iV.iReq) { iNet->Cancel(iV.iReq); iV.iReq = 0; }
        if (iA.iReq) { iNet->Cancel(iA.iReq); iA.iReq = 0; }
        ClearQ(iV); ClearQ(iA);
        if (iVDec) { e72v_close(iVDec); iVDec = NULL; }
        if (iADec) { e72a_close(iADec); iADec = NULL; }
        iV.iReady = iA.iReady = iV.iOffOk = iA.iOffOk = EFalse;
        StartLive(2);
        return;
    }
    if (iThreads && iPieces > 3 && aHttp != 403) { iLiveEnd = ETrue; return; }      // play what is here, then the end
    Fail(aHttp == 403 ? 403 : KErrGeneral, aHttp == 403 ? "YouTube refused the live stream." : "The live stream could not be loaded. Press OK to try again.");
}

void CKPlayer::AskPiece(TStream& s, const yt::Str& aUrl)
{
    yt::Str h = "User-Agent: " + iUa;
    TPtrC8 u((const TUint8*)aUrl.data(), aUrl.size()), hd((const TUint8*)h.data(), h.size());
    // with enough stored, the page's own requests get their turn
    TInt left = iThreads ? BufferedEnd(s) - ClockMs() : 0;
    s.iPrio = left > KSafeMs ? KNetPrioPrefetch : KNetPrioPlayback;
    s.iReq = iNet->Get(u, hd, s.iPrio, StallSecs(s));
    if (s.iReq < 0) { LogF("live: request refused %d", s.iReq); s.iReq = 0; iRetryAt = (TInt)User::NTickCount() + 1000; }
}

void CKPlayer::FetchLive()
{
    if (iLiveEnd) return;
    TUint32 t = User::NTickCount();
    if (iRetryAt && (TInt)(t - (TUint32)iRetryAt) < 0) return;
    iRetryAt = 0;
    TInt now = iThreads ? ClockMs() : KLiveStartMs, a = BufferedEnd(iA), v = BufferedEnd(iV);
    if (iLive == 1) {
        if (iProbe) { if (!iA.iReq) AskPiece(iA, iA.iUrl); return; }
        if (iHead < 0) return;
        TStream* s[2] = { &iA, &iV };
        for (TInt i = 0; i < 2; i++) {
            Urge(*s[i], (i ? v : a) - now);
            if (s[i]->iReq || (i && iOnly && iV.iReady) || (i ? v : a) - now > KAheadMs) continue;
            // past the newest one that is known: it is made in about the length of a piece
            if (s[i]->iNext > iHead && (TInt)(t - iHeadTick) < iPieceMs * (s[i]->iNext - iHead)) continue;
            yt::Str u = s[i]->iUrl;
            TBuf8<24> n; n.Format(_L8("&sq=%d"), s[i]->iNext);
            u.append((const char*)n.Ptr(), n.Length());
            AskPiece(*s[i], u);
        }
        return;
    }
    Urge(iA, a - now);
    TInt n = iList.segs.size();
    TInt last = n ? (TInt)iList.segs[n - 1].seq : -1;
    if (!iListReq && (n == 0 || iA.iNext > last)) {
        if (iList.ended && n) { iLiveEnd = ETrue; LogF("live: the list ended"); return; }
        if ((TInt)(t - iListTick) >= Max(1000, iPieceMs / 2) || iHlsList.empty()) {
            const yt::Str& url = iHlsList.empty() ? iHls : iHlsList;
            yt::Str h = "User-Agent: " + iUa;
            iListTick = t;
            iListReq = iNet->Get(TPtrC8((const TUint8*)url.data(), url.size()), TPtrC8((const TUint8*)h.data(), h.size()), KNetPrioPlayback, iListTries < 3 ? 5 : 0);
            if (iListReq < 0) { LogF("live: request refused %d", iListReq); iListReq = 0; iRetryAt = (TInt)t + 1000; }
        }
    }
    if (!n || iA.iReq || iA.iNext > last || a - now > KAheadMs) return;
    if (iA.iNext < iList.segs[0].seq) { LogF("live: %d pieces missed", (TInt)iList.segs[0].seq - iA.iNext); iA.iNext = (TInt)iList.segs[0].seq; }
    AskPiece(iA, iList.segs[iA.iNext - (TInt)iList.segs[0].seq].url);
}

void CKPlayer::ListDone(TInt aErr, TInt aHttp, const TDesC8& aBody)
{
    if (iState == kt::PError || iState == kt::PNone) return;
    yt::Str body((const char*)aBody.Ptr(), aBody.Length()), info;
    TBool ok = aErr == 0;
    if (ok && iHlsList.empty()) {
        if (body.find("#EXT-X-STREAM-INF") == yt::Str::npos) iHlsList = iHls;      // it is a plain list already
        else {
            ok = yt::HlsPick(body, iHls, iLvMaxH, iHlsList, iW, iH, info);
            LogF("live: list of kinds, %d bytes: %s", aBody.Length(), info.c_str());
            if (ok) { FetchLive(); return; }
            Fail(KErrNotSupported, "This channel has no stream that KeyTube can play.");
            return;
        }
    }
    yt::HlsList l;
    if (ok) ok = yt::HlsRead(body, iHlsList, l) && l.segs.size() > 0;
    if (!ok) {
        if (aErr && Lost(aErr, aHttp, 0)) return;
        iListTries++;
        LogF("live: list failed %d http %d, %d bytes (try %d)", aErr, aHttp, aBody.Length(), iListTries);
        if (iListTries >= (aHttp == 403 ? 4 : 8)) { LiveFailed(aHttp, "no list"); return; }
        iRetryAt = (TInt)User::NTickCount() + 700 * iListTries;
        return;
    }
    iListTries = 0;
    iList = l;
    iPieceMs = l.targetMs;
    if (iA.iNext < 0) {
        TInt i = l.segs.size() - 1, ms = l.segs[i].ms;
        while (i > 0 && ms < LiveBehind()) { i--; ms += l.segs[i].ms; }
        iA.iNext = (TInt)l.segs[i].seq;
        LogF("live: %d pieces of up to %d ms, begin at %d, newest %d", (TInt)l.segs.size(), l.targetMs, iA.iNext, (TInt)l.segs[l.segs.size() - 1].seq);
    }
    FetchLive();
}

void CKPlayer::LiveDone(TStream& s, TInt aErr, TInt aHttp, const TDesC8& aBody)
{
    if (iLive == 1) {
        TInt h = iNet->LastHeadSeq();
        if (h < 0 && !aErr) h = (TInt)yt::LiveSeqOf(aBody.Ptr(), aBody.Length());
        if (h > iHead) { iHead = h; iHeadTick = User::NTickCount(); }
        if (iProbe) {
            LogF("live: newest piece %d, error %d http %d, %d bytes", h, aErr, aHttp, aBody.Length());
            if (h < 0) {
                if (++s.iTries >= 3 || !aErr) LiveFailed(aHttp, "no piece number");
                else iRetryAt = (TInt)User::NTickCount() + 700 * s.iTries;
                return;
            }
            iProbe = EFalse;
            s.iTries = 0;
            TInt back = (LiveBehind() + iPieceMs - 1) / iPieceMs;
            iA.iNext = iV.iNext = iHead > back ? iHead - back + 1 : 0;
            FetchLive();
            return;
        }
    }
    if (aErr || !aBody.Length()) {
        s.iTries++;
        if (aHttp == 403 && s.iMoved == 1) { s.iUrl = s.iUrl0; s.iMoved = 2; }
        TBool edge = iLive == 1 && s.iNext >= iHead;         // not made yet: that is normal
        if (!edge || s.iTries == 1 || s.iTries % 8 == 0) LogF("live: %s %d failed %d http %d (try %d, newest %d)", &s == &iV ? "picture" : "sound", s.iNext, aErr, aHttp, s.iTries, iHead);
        if (s.iTries >= (edge ? 30 : 5)) {
            if (iThreads && iLive == 1 && !edge && iHead - s.iNext > 1) { s.iNext++; s.iTries = 0; }      // a hole
            else if (iThreads && iLive == 2 && aHttp != 403) { s.iNext++; s.iTries = 0; }
            else { LiveFailed(aHttp, "pieces"); return; }
        }
        iRetryAt = (TInt)User::NTickCount() + (edge ? 1000 : 500 * s.iTries);
        if (!iRetryAt) iRetryAt = 1;
        return;
    }
    s.iTries = 0;
    TBool ok = iLive == 1 ? GotNumbered(s, aBody) : GotTs(aBody);
    if (iState == kt::PError) return;
    s.iNext++;
    if (!ok && !iThreads && ++s.iTries >= 1) { LiveFailed(0, "piece not readable"); return; }
    iPieces++;
    if (!iThreads && iV.iReady && iA.iReady) {
        iLock.Wait();
        iSeekMs = iA.iQ.Count() ? iA.iQ[0]->iStartMs : KLiveStartMs;
        iLock.Signal();
        Go();
        if (iState == kt::PError) return;
    }
    FetchLive();
}

TFrag* CKPlayer::NewFrag(const TUint8* aData, TInt aLen)
{
    TFrag* f = new TFrag;
    if (f) f->iData = (TUint8*)User::Alloc(aLen + KPad);
    if (!f || !f->iData) { delete f; LogF("live: no memory for a piece of %d", aLen); return NULL; }
    Mem::Copy(f->iData, aData, aLen);
    Mem::FillZ(f->iData + aLen, KPad);
    f->iLen = aLen;
    return f;
}

TBool CKPlayer::GotNumbered(TStream& s, const TDesC8& aBody)
{
    TFrag* f = NewFrag(aBody.Ptr(), aBody.Length());
    if (!f) return EFalse;
    TMemSource src(f->iData, f->iLen);
    yt::Str err;
    if (!yt::Mp4ReadFragmented(src, f->iT, err) || !f->iT.samples.size() || !f->iT.timescale) {
        const TUint8* b = f->iData;                          // zeros follow a short one
        LogF("live: bad piece %d (%s), %d bytes, begins %02x%02x%02x%02x %02x%02x%02x%02x", s.iNext, err.c_str(), aBody.Length(), b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]);
        delete f;
        return EFalse;
    }
    if (!s.iReady) {
        if (&s == &iV ? !OpenPicture(f->iT.stsd) : !OpenSound(f->iT.stsd)) { delete f; return EFalse; }
        s.iReady = ETrue;
    }
    AddLive(s, f);
    return ETrue;
}

TBool CKPlayer::GotTs(const TDesC8& aBody)
{
    yt::Str* vd = new yt::Str; yt::Str* ad = new yt::Str;
    yt::Mp4Track v, a; yt::Str err;
    TBool ok = vd && ad && yt::TsRead(aBody.Ptr(), aBody.Length(), *vd, v, *ad, a, err);
    if (ok && (!iV.iReady || !iA.iReady)) {                  // the first piece must have both
        if (!v.samples.size() || !a.samples.size()) { err = "one part is missing"; ok = EFalse; }
        else {
            const TUint8* h = (const TUint8*)ad->data();     // the sound's own header says what the decoder needs
            TInt type = (h[2] >> 6) + 1, rate = h[2] >> 2 & 15, ch = (h[2] & 1) << 2 | h[3] >> 6;
            TUint8 asc[2] = { (TUint8)(type << 3 | rate >> 1), (TUint8)(rate << 7 | ch << 3) };
            iVDec = e72v_open(NULL, 0);
            iADec = e72a_open(asc, 2);
            if (!iVDec || !iADec) { Fail(KErrNotSupported, "The decoders could not start."); ok = EFalse; }
            else iV.iReady = iA.iReady = ETrue;
        }
    }
    if (!ok) LogF("live: bad piece %d (%s), %d bytes", iA.iNext, err.c_str(), aBody.Length());
    if (ok && a.samples.size()) {
        TFrag* f = NewFrag((const TUint8*)ad->data(), ad->size());
        if (f) {
            for (size_t i = 0; i < a.samples.size(); i++) {  // without the ADTS headers
                TInt n = f->iData[(TInt)a.samples[i].pos + 1] & 1 ? 7 : 9;
                a.samples[i].pos += n; a.samples[i].size -= n;
            }
            f->iT = a; AddLive(iA, f);
        }
    }
    if (ok && v.samples.size()) {
        TFrag* f = NewFrag((const TUint8*)vd->data(), vd->size());
        if (f) { f->iT = v; AddLive(iV, f); }
    }
    delete vd; delete ad;
    return ok;
}

// Moves the times of a piece to the film time and puts it in line.
void CKPlayer::AddLive(TStream& s, TFrag* f)
{
    TStream& o = &s == &iV ? iA : iV;
    yt::Mp4Track& t = f->iT;
    const yt::Mp4Sample& z = t.samples[t.samples.size() - 1];
    TInt64 raw = (TInt64)(t.samples[0].dts * 1000 / t.timescale), end = (TInt64)((z.dts + z.duration) * 1000 / t.timescale);
    if (!s.iOffOk) {
        s.iOff = o.iOffOk ? o.iOff : raw - KLiveStartMs;
        TInt64 far = raw - s.iOff - (o.iOffOk ? o.iEnd : KLiveStartMs);
        if (far > 60000 || far < -60000) s.iOff = raw - (o.iEnd > KLiveStartMs + iPieceMs ? o.iEnd - iPieceMs : KLiveStartMs);   // other times than the other stream
        s.iOffOk = ETrue;
        LogF("live: %s begins at %d s of the channel, %d samples of %d", &s == &iV ? "picture" : "sound", (TInt)(raw / 1000), t.samples.size(), t.timescale);
    } else if (!(iOnly && &s == &iV)) {
        TInt64 jump = raw - s.iOff - s.iEnd;
        if (s.iEnd && (jump > 4000 || jump < -1500) && !(o.iOffOk && o.iOff == s.iOff && jump > 0 && jump < 90000 && &s == &iV)) {
            LogF("live: times of the %s jump by %d ms", &s == &iV ? "picture" : "sound", (TInt)jump);
            s.iOff += jump;
        }
    }
    TInt64 off = s.iOff * (TInt64)t.timescale / 1000;
    for (size_t i = 0; i < t.samples.size(); i++) {
        TInt64 d = (TInt64)t.samples[i].dts - off;
        t.samples[i].dts = d > 0 ? (yt::U64)d : 0;
    }
    f->iStartMs = (TInt)(raw - s.iOff);
    f->iEndMs = (TInt)(end - s.iOff);
    if (f->iStartMs < 0) f->iStartMs = 0;
    if (f->iEndMs <= f->iStartMs) f->iEndMs = f->iStartMs + 1;
    s.iEnd = f->iEndMs;
    f->iGen = iGen;
    iLock.Wait();
    TInt e = s.iQ.Append(f);
    iLock.Signal();
    if (e != KErrNone) delete f;
}

// ------------------------------------------------------------------ clock and pictures (UI thread)
TInt CKPlayer::ClockMs()
{
    TInt ms = iClockMs;
    if (iClockRun && !iHold && !iPaused) {
        TInt d = (TInt)(User::NTickCount() - iClockTick);
        if (d > 0) ms += d < 250 ? d : 250;
    }
    if (iDurMs && ms > iDurMs) ms = iDurMs;
    return ms;
}

void CKPlayer::ShowDue()
{
    if (iState == kt::PNone || iState == kt::PError || !iV.iReady || !iA.iReady) return;
    if (!iPicW || iHold || iPaused) iStillGen = -1;
    TInt now = ClockMs();
    // newest picture that is due; older ones are let go
    TInt best = -1;
    for (TInt i = 0; i < KPics; i++) {
        TPic& p = iPics[i];
        if (!p.iFull) continue;
        if (p.iGen != iGen || !iPicW) { p.iFull = EFalse; continue; }
        TBool due = p.iMs <= now + 12 || iShown.iWidth == 0;
        if (!due) continue;
        if (best >= 0 && iPics[best].iMs < p.iMs) { iPics[best].iFull = EFalse; best = i; iLost++; }
        else if (best < 0) best = i;
        else { p.iFull = EFalse; iLost++; }
    }
    if (best >= 0) {
        TPic& p = iPics[best];
        TUint32 scr = User::NTickCount();
        TSize sz(p.iW, p.iH);
        TInt e = KErrNone;
        if (iBmpSize != sz) {
            iBmp->Reset();
            iBmpSize = TSize(0, 0);
            e = iBmp->Create(sz, i32 ? EColor16MU : EColor64K);
            if (e == KErrNone) iBmpSize = sz;
        }
        if (e == KErrNone) {
            TInt line = p.iW * (i32 ? 4 : 2), stride = CFbsBitmap::ScanLineLength(p.iW, i32 ? EColor16MU : EColor64K);
            iBmp->LockHeap();
            TUint8* d = (TUint8*)iBmp->DataAddress();
            if (stride == line) Mem::Copy(d, p.iBuf, line * p.iH);
            else for (TInt y = 0; y < p.iH; y++) Mem::Copy(d + y * stride, p.iBuf + y * line, line);
            iBmp->UnlockHeap();
            iShown = sz;
        }
        p.iFull = EFalse;
        iObs.PlayerPicture();
        TUint32 tick = User::NTickCount();
        if (iClockRun && !iHold && !iPaused && iState == kt::PPlaying && iPicW && User::NTickCount() - iGoneOn > 1000) {
            TInt still = iStillGen == iGen ? (TInt)(tick - iStillTick) : 0;
            if (still > iStillMax) iStillMax = still;
            if (still > 250) iStillN++;
            iStillGen = iGen;
        } else iStillGen = -1;                              // the start, a jump and a pause do not count
        iStillTick = tick;
        iShownN++;
        iScrMs += (TInt)(User::NTickCount() - scr);
    }
}

void CKPlayer::Poll()
{
    if (iState == kt::PNone || iState == kt::PError) return;
    Fetch();
    if (iSoundErr && iThreads) { TInt e = iSoundErr; iSoundErr = 0; LogF("play: sound error %d", e); Fail(e, "The phone's sound is busy. Press OK to try again."); return; }
    if (!iV.iReady || !iA.iReady) return;
    TInt now = ClockMs(), a = BufferedEnd(iA), v = BufferedEnd(iV);
    TInt need = iRanDry && !iLive ? KRestartMs : KStartMs;
    TBool enough = (a - now >= need || AtEnd(iA)) && (v - now >= need || iOnly || AtEnd(iV));
    if (iHold && enough && !iEnded) {
        TBool pic = !iPicW || iOnly;                         // wait for the first picture when it is visible
        for (TInt i = 0; i < KPics && !pic; i++) if (iPics[i].iFull && iPics[i].iGen == iGen) pic = ETrue;
        if ((pic || AtEnd(iV)) && iState == kt::PPlaying) LogF("play: short gap in the sound at %d ms", now);
        if (pic || AtEnd(iV)) { iHold = 0; iRanDry = EFalse; if (!iPaused) iState = kt::PPlaying; }
    }
    if (iEnded && iState != kt::PEnded) { iState = kt::PEnded; LogF("play: end, %d pictures, %d dropped, level %d", iDecoded, iDropped, iLevel); }
    else if (iHold && iState == kt::PPlaying) { iState = kt::PBuffering; iRanDry = ETrue; LogF("play: buffering at %d ms (sound to %d, picture to %d)", now, a, v); }
    ShowDue();
    // automatic frame rate: pictures get lost again and again, so go to an even half
    if (iState != kt::PPlaying) iGoTick = User::NTickCount();
    if (User::NTickCount() - iGoTick < 4000) { iLostTick = User::NTickCount(); iLostN = iLost; }     // the first seconds do not count
    else if (iRateMode == 0 && !iHalf && User::NTickCount() - iLostTick > 6000) {
        if (iLost - iLostN >= 5) { iHalf = 1; LogF("play: %d pictures lost in 6 s, half frame rate from now", iLost - iLostN); }
        iLostTick = User::NTickCount(); iLostN = iLost;
    }
    if (User::NTickCount() - iLogTick > 10000 && iState == kt::PPlaying) {
        iLogTick = User::NTickCount();
        TInt ram = 0;
        HAL::Get(HALData::EMemoryRAMFree, ram);
        TInt n = iDecIn ? iDecIn : 1, m = iShownN ? iShownN : 1;
        if (iLive) LogF("live: way %d, sound %d Hz, next piece %d, newest %d", iLive, iRate, iA.iNext, iLive == 1 ? iHead : iList.segs.size() ? (TInt)iList.segs[iList.segs.size() - 1].seq : -1);
        LogF("play: %d ms, sound to %d, picture to %d, late %d ms, level %d, lost %d, %s rate, RAM %d KB", now, a, v, iLate, iLevel, iLost, iHalf ? "half" : "full", ram / 1024);
        LogF("play: %d decoded, %d shown, %d dropped, %d jumps; per picture: decode %d us, colours %d us, screen %d us", iDecIn, iShownN, iDropped, iJumps,
             iDecMs * 1000 / n, iBlitMs * 1000 / m, iScrMs * 1000 / m);
        LogF("play: longest still picture %d ms, %d over 250 ms, sound device empty %d times", iStillMax, iStillN, iUnder);
        iDecIn = iShownN = iDecMs = iBlitMs = iScrMs = 0; iStillMax = 0;
    }
}

// ------------------------------------------------------------------ threads
TInt CKPlayer::StartThreads()
{
    iQuit = 0; iSoundErr = 0;
    iSFrag = NULL; iSmp = 0; iSGen = -1; iOpenState = 0; iMarkN = 0; iWritten = iCopied = 0;
    TBuf<32> n;
    n.Format(_L("KtSnd%x"), (TInt)User::NTickCount());
    TInt e = iSoundThr.Create(n, SoundMain, 0x14000, NULL, this);
    if (e != KErrNone) { LogF("play: sound thread %d", e); return e; }
    n.Format(_L("KtPic%x"), (TInt)User::NTickCount());
    // 0x14000 (80 KB) is the most Symbian allows for any thread; more gives KErrTooBig (-40)
    e = iPicThr.Create(n, PicMain, 0x14000, NULL, this);
    if (e != KErrNone) { LogF("play: picture thread %d", e); iSoundThr.Kill(0); iSoundThr.Close(); return e; }
    iThreads = ETrue;
    iSoundThr.SetPriority(EPriorityMore);
    iPicThr.SetPriority(EPriorityLess);
    iSoundThr.Resume();
    iPicThr.Resume();
    return KErrNone;
}

void CKPlayer::StopThreads()
{
    if (!iThreads) return;
    iQuit = 1;
    TRequestStatus st;                      // not logged on earlier: a dying thread would send a stray signal
    iPicThr.Logon(st);
    User::WaitForRequest(st);
    iSoundThr.Logon(st);
    User::WaitForRequest(st);
    if (iPicThr.ExitType() == EExitPanic) { TExitCategoryName c = iPicThr.ExitCategory(); TBuf8<32> c8; c8.Copy(c); LogF("play: picture thread panic %S %d", &c8, iPicThr.ExitReason()); }
    if (iSoundThr.ExitType() == EExitPanic) { TExitCategoryName c = iSoundThr.ExitCategory(); TBuf8<32> c8; c8.Copy(c); LogF("play: sound thread panic %S %d", &c8, iSoundThr.ExitReason()); }
    iPicThr.Close();
    iSoundThr.Close();
    iThreads = EFalse;
}

// ------------------------------------------------------------------ fragments (decoder threads)
TFrag* CKPlayer::Take(TStream& s, TInt aGen)
{
    TFrag* f = NULL;
    iLock.Wait();
    if (aGen == iGen && s.iQ.Count() && s.iQ[0]->iGen == aGen) {
        f = s.iQ[0];
        s.iQ.Remove(0);
        s.iTakenEndMs = f->iEndMs;
        s.iHeldS = f->iStartMs; s.iHeldE = f->iEndMs;
    }
    iLock.Signal();
    return f;
}

TBool CKPlayer::Drop(TStream& s, TFrag*& f, TInt aGen)
{
    iLock.Wait();
    TBool ok = aGen == iGen;
    if (ok) s.iHeldS = s.iHeldE = 0;
    iLock.Signal();
    if (ok) { delete f; f = NULL; }
    return ok;
}

TInt CKPlayer::NewGen(TStream& s, TFrag*& f)
{
    iLock.Wait();
    TInt g = iGen;
    TBool keep = f && s.iHeldE && iSeekMs >= s.iHeldS && iSeekMs < s.iHeldE && s.iHeldS == f->iStartMs;
    if (!keep) s.iHeldS = s.iHeldE = 0;
    iLock.Signal();
    if (!keep) { delete f; f = NULL; }
    return g;
}

// ------------------------------------------------------------------ sound thread
TInt CKPlayer::SoundMain(TAny* aP)
{
    CKPlayer* p = (CKPlayer*)aP;
    CTrapCleanup* cl = CTrapCleanup::New();
    if (!cl) { p->iSoundErr = KErrNoMemory; return KErrNoMemory; }
    TRAPD(e, p->SoundRunL());
    if (e != KErrNone) p->iSoundErr = e;
    delete p->iSTimer; p->iSTimer = NULL;
    if (p->iOut) { p->iOut->Stop(); delete p->iOut; p->iOut = NULL; }
    delete p->iSFrag; p->iSFrag = NULL;
    CActiveScheduler* s = CActiveScheduler::Current();
    CActiveScheduler::Install(NULL);
    delete s;
    delete cl;
    return KErrNone;
}

void CKPlayer::SoundRunL()
{
    CActiveScheduler* s = new (ELeave) CActiveScheduler;
    CActiveScheduler::Install(s);
    // decode one frame first: it tells the sample rate
    iRate = 0;
    iSTimer = CPeriodic::NewL(CActive::EPriorityStandard);
    iSTimer->Start(15000, 15000, TCallBack(SoundTick, this));
    CActiveScheduler::Start();
}

TInt CKPlayer::SoundTick(TAny* aP)
{
    CKPlayer* p = (CKPlayer*)aP;
    if (p->iQuit) { CActiveScheduler::Stop(); return 0; }
    if (p->iOpenState == 0) {
        // the head says the rate: mdia timescale of an AAC track is its sample rate
        TInt r = (TInt)p->iA.iTrack.timescale;
        if (p->iLive) {                                          // live: decode a little to learn it (HE-AAC doubles it)
            p->iLock.Wait();
            TFrag* f = p->iA.iQ.Count() ? p->iA.iQ[0] : NULL;
            p->iLock.Signal();
            r = 0;
            for (TInt i = 0; f && i < 4 && i < (TInt)f->iT.samples.size(); i++) {
                const yt::Mp4Sample& m = f->iT.samples[i];
                if (m.pos + m.size <= (yt::U64)f->iLen) e72a_decode(p->iADec, f->iData + (TInt)m.pos, (TInt)m.size, (TInt16*)p->iPcm[0], &r);
            }
            e72a_flush(p->iADec);
            if (r <= 0) r = 44100;
        }
        p->iRate = r;
        p->iSet.Query();
        p->iSet.iSampleRate = r == 48000 ? TMdaAudioDataSettings::ESampleRate48000Hz : r == 22050 ? TMdaAudioDataSettings::ESampleRate22050Hz :
                              r == 24000 ? TMdaAudioDataSettings::ESampleRate24000Hz : r == 32000 ? TMdaAudioDataSettings::ESampleRate32000Hz :
                              TMdaAudioDataSettings::ESampleRate44100Hz;
        p->iSet.iChannels = TMdaAudioDataSettings::EChannelsStereo;
        p->iSet.iFlags = TMdaAudioDataSettings::ENoNetworkRouting;
        p->iSet.iVolume = 0;
        p->iOpenState = 1;
        TRAPD(e, p->iOut = CMdaAudioOutputStream::NewL(*p, 80, EMdaPriorityPreferenceTimeAndQuality));
        if (e != KErrNone) { p->iSoundErr = e; p->iOpenState = 3; return 1; }
        p->iOut->Open(&p->iSet);
        return 1;
    }
    if (p->iOpenState != 2) return 1;
    if (p->iVolSet) { p->iVolSet = EFalse; p->iOut->SetVolume(p->iOut->MaxVolume() * p->iVol / 10); }
    // position of the sound coming out now -> film time
    TInt64 pos = p->iOut->Position().Int64() * p->iRate / 1000000;
    if (pos == 0 && p->iCopied > p->iRate) pos = p->iCopied - p->iRate / 5;    // a phone that does not report it
    for (TInt i = p->iMarkN - 1; i >= 0; i--) {
        TMark& m = p->iMarks[i];
        if (pos < m.iAt) continue;
        if (m.iMs >= 0 && m.iGen == p->iGen) {
            TInt64 in = pos - m.iAt;
            if (in > m.iLen) in = m.iLen;
            TInt ms = m.iMs + (TInt)(in * 1000 / p->iRate);
            if (ms != p->iClockMs || !p->iClockRun) { p->iClockTick = User::NTickCount(); p->iClockMs = ms; }
            p->iClockGen = m.iGen;
            p->iClockRun = 1;
        } else p->iClockRun = 0;
        break;
    }
    return 1;
}

void CKPlayer::MaoscOpenComplete(TInt aErr)
{
    if (aErr != KErrNone) { iSoundErr = aErr; iOpenState = 3; return; }
    TRAPD(e, iOut->SetAudioPropertiesL(iSet.iSampleRate, iSet.iChannels));
    if (e != KErrNone) { iSoundErr = e; iOpenState = 3; return; }
    iOut->SetPriority(80, EMdaPriorityPreferenceTimeAndQuality);
    iOut->SetVolume(iOut->MaxVolume() * iVol / 10);
    iVolSet = EFalse;
    iOpenState = 2;
    for (TInt i = 0; i < KBufs; i++) FillSound(i);
}

void CKPlayer::MaoscBufferCopied(TInt aErr, const TDesC8& aBuf)
{
    if (iQuit || iOpenState != 2) return;
    if (aErr != KErrNone && aErr != KErrUnderflow) { if (aErr != KErrAbort && aErr != KErrCancel) iSoundErr = aErr; return; }
    for (TInt i = 0; i < KBufs; i++)
        if (iPcm[i] == aBuf.Ptr()) { iCopied += aBuf.Length() / 4; FillSound(i); return; }
}

void CKPlayer::MaoscPlayComplete(TInt aErr)
{
    if (iQuit || iOpenState != 2) return;
    if (aErr == KErrUnderflow) iUnder++;
    if (aErr == KErrUnderflow || aErr == KErrNone) return;       // the next buffer goes on
    iSoundErr = aErr;                                            // taken by a call, or gone
}

// Writes the next piece of sound, or silence while waiting or paused (this keeps the stream and
// its clock alive).
void CKPlayer::FillSound(TInt aBuf)
{
    TInt ms = -1, n = 0;
    TInt16* out = (TInt16*)iPcm[aBuf];
    if (!iHold && !iPaused) n = DecodeSound(out, KFramesPerBuf, ms);
    if (n <= 0) { n = iRate / 25; Mem::FillZ(out, n * 4); ms = -1; }
    if (iMarkN == KMarks) { for (TInt i = 1; i < KMarks; i++) iMarks[i - 1] = iMarks[i]; iMarkN--; }
    TMark& m = iMarks[iMarkN++];
    m.iAt = iWritten; m.iMs = ms; m.iLen = n; m.iGen = iSGen;
    iWritten += n;
    iPcmPtr[aBuf].Set(iPcm[aBuf], n * 4);
    TRAPD(e, iOut->WriteL(iPcmPtr[aBuf]));
    if (e != KErrNone) iSoundErr = e;
}

TInt CKPlayer::DecodeSound(TInt16* aOut, TInt aMaxFrames, TInt& aMs)
{
    TInt got = 0;
    aMs = -1;
    for (TInt k = 0; k < aMaxFrames;) {
        if (iSGen != iGen) {                                     // a seek
            iSGen = NewGen(iA, iSFrag);
            iSmp = 0;
            e72a_flush(iADec);
            if (got) return 0;                                   // decoded for the old place
        }
        if (iSFrag && iSmp >= (TInt)iSFrag->iT.samples.size() && !Drop(iA, iSFrag, iSGen)) continue;
        if (!iSFrag) {
            iSFrag = Take(iA, iSGen);
            iSmp = 0;
            if (!iSFrag) {
                if (iSGen != iGen) continue;
                if (AtEnd(iA) && !iA.iReq) { if (!got) iEnded = 1; }
                else if (!got) iHold = 1;                        // ran dry: wait for more
                return got;
            }
        }
        const yt::Mp4Sample& s = iSFrag->iT.samples[iSmp++];
        TInt ms = (TInt)(s.dts * 1000 / iSFrag->iT.timescale);
        if (s.pos + s.size > (yt::U64)iSFrag->iLen) continue;
        TInt rate = 0;
        TInt n = e72a_decode(iADec, iSFrag->iData + (TInt)s.pos, (TInt)s.size, aOut + got * 2, &rate);
        if (n <= 0) continue;
        if (ms + 30 < iSeekMs) continue;                         // before the wanted place
        if (aMs < 0) aMs = ms;
        got += n;
        k++;
    }
    return got;
}

// ------------------------------------------------------------------ picture thread
TInt CKPlayer::PicMain(TAny* aP)
{
    CTrapCleanup* cl = CTrapCleanup::New();
    if (!cl) return KErrNoMemory;
    ((CKPlayer*)aP)->PicRun();
    delete cl;
    return KErrNone;
}

// is it a picture with an odd number, counted from any other picture of the film?
static TBool Odd(TInt aMs, TReal aFirst, TReal aStep)
{
    TInt n = (TInt)((aMs + 0.5 - aFirst) / aStep + 100000.5);
    return n & 1;
}

void CKPlayer::PicRun()
{
    TFrag* f = NULL;
    TInt smp = 0, gen = -1, good = 0, need = 60;
    TUint32 out = User::NTickCount();                        // when the last picture was handed over
    TBool skipToKey = EFalse;
    TReal step = 0, first = 0;                               // time of one picture (ms), a picture's time: for the even half rate
    while (!iQuit) {
        if (gen != iGen) {
            gen = NewGen(iV, f);
            smp = 0;
            e72v_flush(iVDec);
            skipToKey = EFalse;
        }
        TInt clock = iClockMs;
        if (iClockRun && !iHold && !iPaused) clock += Min((TInt)(User::NTickCount() - iClockTick), 250);
        if (f && smp >= (TInt)f->iT.samples.size() && !Drop(iV, f, gen)) continue;
        if (!f) {
            // far behind and a newer piece is here: go straight to it (each piece starts with a whole picture)
            iLock.Wait();
            while (gen == iGen && iV.iQ.Count() > 1 && iV.iQ[1]->iStartMs <= clock) { delete iV.iQ[0]; iV.iQ.Remove(0); skipToKey = ETrue; }
            iLock.Signal();
            f = Take(iV, gen);
            smp = 0;
            if (!f) { User::After(20000); continue; }
            if (skipToKey) { e72v_flush(iVDec); skipToKey = EFalse; }
            TInt cnt = f->iT.samples.size();
            TReal ms = cnt ? (TReal)(f->iEndMs - f->iStartMs) / cnt : 0;
            static const TReal known[] = { 1001.0 / 24, 1000.0 / 24, 40, 1001.0 / 30, 1000.0 / 30, 20, 1001.0 / 60, 1000.0 / 60 };
            for (TInt i = 0; i < 8; i++) if (ms > known[i] * 0.9995 && ms < known[i] * 1.0005) { ms = known[i]; break; }
            if (cnt > 9 && (step == 0 || ms > step * 1.02 || ms < step * 0.98)) { step = ms; first = (TReal)(TInt)yt::Mp4SampleMs(f->iT, 0); }
        }
        if (!iPicW) {                                            // not on the screen: save the battery
            if (f->iEndMs <= clock) { if (Drop(iV, f, gen)) skipToKey = ETrue; }
            else {
                User::After(100000);
                if (iPicW) {                                     // back: catch up inside this piece, or skip on
                    if (f->iEndMs - clock < 1500) { if (Drop(iV, f, gen)) skipToKey = ETrue; }
                    else { e72v_flush(iVDec); smp = 0; }
                }
            }
            continue;
        }
        const yt::Mp4Sample& s = f->iT.samples[smp];
        TInt ms = (TInt)yt::Mp4SampleMs(f->iT, smp);
        smp++;
        if (s.pos + s.size > (yt::U64)f->iLen) continue;
        TInt behind = iHold ? 0 : clock - ms;
        iLate = behind;
        // far behind: go on with the next piece as soon as it is nearly due (each starts with a whole picture)
        if (behind > 1500 && f->iEndMs - clock < 350) {
            iLock.Wait();
            TBool next = gen == iGen && iV.iQ.Count() > 0;
            iLock.Signal();
            if (next) { iJumps++; if (Drop(iV, f, gen)) skipToKey = ETrue; continue; }
        }
        // too slow: 1, 2 leave out the smoothing filter, 3 also pictures that no other needs (leaving out
        // more spoils the others). Quickly up, slowly down; a level that was too low once is tried again later each time.
        // At half rate a picture that is a little late is still shown (it keeps the movement even); leaving out
        // unneeded ones begins earlier instead.
        TInt want = behind > (iHalf ? 220 : 450) ? 3 : behind > 180 ? 2 : behind > 90 ? 1 : 0;
        if (want > iLevel) { iLevel = want; good = 0; if (need < 1500) need += need / 2; }
        else if (behind < -40) { if (++good > need) { good = 0; if (iLevel > 0) iLevel--; } }
        TBool half = iHalf && step > 5 && step < 49;            // films of about 24 pictures a second and more
        e72v_speed(iVDec, (ms + 40 < iSeekMs ? 2 : iLevel) | (half && Odd(ms, first, step) ? 8 : 0));
        TUint32 t0 = User::NTickCount();
        E72Frame fr;
        TInt r = e72v_decode(iVDec, f->iData + (TInt)s.pos, (TInt)s.size, ms, &fr);
        iDecMs += (TInt)(User::NTickCount() - t0);
        iDecIn++;
        if (r != 1) continue;
        iDecoded++;
        if (fr.pts_ms + 40 < iSeekMs) continue;
        if (half && Odd(fr.pts_ms, first, step)) continue;       // hidden, always every second one: an even movement
        // late pictures are left out to catch up, but some are always shown: a late picture is better than none
        TInt late = iHold ? 0 : clock - fr.pts_ms;
        if (late > (half ? 320 : 120) && User::NTickCount() - out < (late > 1000 ? 300u : 160u)) { iDropped++; iLost++; continue; }
        TInt w = iPicW, h = iPicH;
        if (w <= 0 || h <= 0) continue;
        TInt slot = -1;
        while (!iQuit && gen == iGen && iPicW) {
            for (TInt i = 0; i < KPics; i++) if (iPics[i].iBuf && !iPics[i].iFull) { slot = i; break; }
            if (slot >= 0) break;
            User::AfterHighRes(8000);
        }
        if (slot < 0) continue;
        TPic& p = iPics[slot];
        t0 = User::NTickCount();
        if (i32) e72_blit32(&fr, (unsigned int*)p.iBuf, w * 4, w, h);
        else e72_blit16(&fr, (unsigned short*)p.iBuf, w * 2, w, h);
        iBlitMs += (TInt)(User::NTickCount() - t0);
        p.iMs = fr.pts_ms; p.iW = w; p.iH = h; p.iGen = gen;
        p.iFull = ETrue;
        out = User::NTickCount();
    }
    delete f;
}
