// CNet: see net.h. Worker/socket/entropy code adapted from retrotls/symbian/src/retrotls.cpp
// (RetroTLS 0.4.0, MIT). One worker thread owns RSocketServ/RConnection/rtls_ctx.
#include <e32base.h>
#include <e32std.h>
#include <e32math.h>
#include <es_sock.h>
#include <in_sock.h>
#include <commdbconnpref.h>
#include <commdb.h>
#include <es_enum.h>
#include <f32file.h>
#include <hal.h>
#include <random.h>
#include <ezlib.h>

#include "rtls.h"
#include "net.h"
#include "log.h"
#include "storage.h"

enum { ST_FREE = 0, ST_QUEUED, ST_RUNNING, ST_DELIVER, ST_RELEASE };

const TInt KMaxJobs = 64;
const TInt KPollUs = 100000;
const TInt KDnsSecs = 40;
const TInt KConnectSecs = 40;
const TInt KIoSecs = 60;
const TInt KStartSecs = 20;        // RConnection::Start cap (worker thread), first access point
const TInt KStartNextSecs = 12;    // the same for each fallback access point
const TInt KMaxStartTries = 5;     // access points tried per attempt
const TInt KOfflineBackoffSecs = 20; // after every access point failed, fail fast for this long
const TInt KWorkerStack = 0x10000;
const TInt KWorkerHeapMin = 0x20000;
// Files are opened EFileShareAny so the video stream can read a file while its next piece
// is appended (vfetch's windows).
const TInt KWorkerHeapMax = 0x1400000;  // 20 MB: an 8 MB body can double while it grows
const TInt KFileBuf = 16384;
const TInt KMaxHeaders = 32768;
const TInt KMaxPostBody = 0x40000;
const TInt KMaxRetries = 3;

struct TJob {
    volatile TInt iState;
    volatile TInt iCancel;
    volatile TInt iDone;
    volatile TInt iTotal;
    TInt iId, iPrio, iIap, iRetries, iStall;
    TBool iCut;
    char* iMoved;          // address after redirects, WORKER heap; NULL = none
    TBool iAppend;
    TInt iRangeFrom;
    char* iUrl;            // UI heap, freed by the UI thread after delivery
    char* iHeaders;
    TUint8* iPost;
    TInt iPostLen;
    TFileName* iPath;      // NULL = memory mode
    // result
    TInt iErr, iHttp, iMs, iHeadSeq, iKeep;
    TBool iReused;
    TUint8* iBody;         // WORKER heap, freed by the worker
    TInt iBodyLen, iBodyCap;
};

struct TNetImpl {
    TJob iJobs[KMaxJobs];
    TInt iNextId, iLastHead, iLastKeep; const char* iLastUrl;
    RCriticalSection iLock;
    RSemaphore iSem;
    RThread iThread;
    RThread iUi;
    TBool iThreadUp;
    volatile TInt iQuit;
    volatile TInt iDropReq;   // UI asked the worker to close the idle connection
    volatile TInt iSignalled;
    volatile TInt iIap;
    volatile TInt iMaxBody;
    volatile TInt iOffline;        // 1 = the last connection start failed
    volatile TInt iRetryNow;       // UI asks: skip the back-off once
    volatile TInt iDropNow;        // the connection may not be used any more (mobile data was switched off)
    volatile TInt iMobile;         // mobile data is allowed (a setting)
    volatile TInt iDisabled;       // offline mode (a setting): never start a connection
    TInt iLastMs;
    TBool iLastReused;
    CNet* iOwner;
    class CNetWatch* iWatch;
    TInt iCrashes;
};

// Tells the UI thread when the worker thread ends by itself (a panic). Without it every request would wait for ever.
class CNetWatch : public CActive
{
public:
    CNetWatch(CNet& aNet, RThread& aThr) : CActive(EPriorityStandard), iNet(aNet), iThr(aThr) { CActiveScheduler::Add(this); }
    ~CNetWatch() { Cancel(); }
    void Watch() { iThr.Logon(iStatus); SetActive(); }
private:
    void RunL() { iNet.WorkerGone(); }
    void DoCancel() { iThr.LogonCancel(iStatus); }
    CNet& iNet;
    RThread& iThr;
};
const TInt KMaxCrashes = 8;        // new starts of the worker thread in one run of the app

static const char* StrStr(const char* aHay, const char* aNeedle)
{
    for (; *aHay; aHay++) {
        const char *a = aHay, *b = aNeedle;
        while (*a && *b && *a == *b) { a++; b++; }
        if (!*b) return aHay;
    }
    return NULL;
}

static void CopyN(char* aDst, const TDesC8& aSrc)
{
    Mem::Copy(aDst, aSrc.Ptr(), aSrc.Length());
    aDst[aSrc.Length()] = 0;
}

// ------------------------------------------------------------------ worker

enum { W_RESOLVER, W_SOCKET, W_CONN };

// One kept-open connection per server. Watching while downloading alternates between two or three
// servers: with a single connection each piece opened a new one, and the phone's connect then
// often hung for 9 s.
const TInt KLanes = 4;
struct TLane
{
    RSocket iSock;
    TBool iSockOpen;
    rtls_ctx* iCtx;
    char iHost[RTLS_HOST_MAX];
    TInt iUse;
};

struct TIapList;

class CWorker
{
public:
    TNetImpl* iM;
    RFs iFs;
    RSocketServ iSs;
    RConnection iConn;
    TBool iConnOpen;
    TBool iConnUp;
    TInt iConnIap;
    TBool iFreshConn;
    RHostResolver iRes;
    TLane iLanes[KLanes];
    TInt iL;                // the lane of the running job
    TInt iLaneClock;
    RTimer iTimer;
    TJob* iJob;
    TBool iPreempted;
    TBool iSawReuse;
    TUint32 iTlsAt; TInt iTlsMs;    // handshake time of the running request
    RFile iFile;
    TBool iFileOpen;
    TUint8* iFbuf;
    TInt iFlen;
    TInt iAppendBase;
    TUint32 iTimings[16];
    TInt iTimingN;
    TUint32 iFailTick;      // User::NTickCount() of the last failed start (0 = none)
    TInt iFailErr;
    TInt iThumbN, iThumbErr, iThumbMs;   // thumbnail jobs: logged 1 line per 20
    rtls_io iIo;

    TInt Secs(TInt aUsual) const { return iJob && iJob->iStall > 0 && iJob->iStall < aUsual ? iJob->iStall : aUsual; }
    // addresses of the last servers: saves a name lookup for each new connection. The address is a plain number:
    // a TInetAddr is a descriptor, and one that was cleared with zeros has room for 0 bytes (0.5.2 died of that)
    struct TKnown { char iHost[RTLS_HOST_MAX]; TUint32 iIp; TUint32 iAt; };
    enum { KKnown = 6 };
    TKnown iKnown[KKnown]; TInt iKnownN;
    TKnown* Find(const char* aHost);
    TBool Known(const char* aHost, TInetAddr& aAddr);
    void Remember(const char* aHost, TUint32 aIp);
    void Forget(const char* aHost) { TKnown* k = Find(aHost); if (k) k->iHost[0] = 0; }
    TInt Wait(TRequestStatus& aStat, TInt aSecs, TInt aWhich);
    void CancelOp(TInt aWhich);
    TInt StartNet();
    enum { KBad = 8 };
    struct TBad { TInt iIap; TUint32 iAt; } iBad[KBad];       // started, but no internet behind it
    TInt iIapNow;
    TBool iProved;                                          // a server answered on this connection
    TBool IsBad(TInt aIap);
    TBool LeadsNowhere();
    void MarkBad(TInt aIap);
    void Proved();
    TBool Another(TInt aAttempt, TInt aMax, TInt aErr);
    TInt OpenConn();
    TInt ReadIntFile(const TDesC& aPath);
    void ListIaps(TInt aRequested, TIapList& aOut);
    void StopNet();
    void Entropy(unsigned char* aBuf, size_t aLen);
    void RunJob(TJob* aJob);
    TInt UnzipFile(const TDesC& aPath);
    void SetupIo();
    TLane& L() { return iLanes[iL]; }
    void PickLane(const char* aUrl);
    void DropConn();
    TInt Flush();
    TBool ShouldAbort();
    void AddTiming() { iTimings[iTimingN++ & 15] = User::FastCounter(); }
};

// Abort the running job: user cancel, shutdown, or a more urgent job waiting
// while this one is prefetch/thumbnail class (it is requeued).
TBool CWorker::ShouldAbort()
{
    if (iM->iQuit || (iJob && (iJob->iCancel || iJob->iCut))) return ETrue;
    if (iJob && iJob->iPrio >= KNetPrioPrefetch && iJob->iRetries < KMaxRetries) {
        TBool urgent = EFalse;
        iM->iLock.Wait();
        for (TInt i = 0; i < KMaxJobs; i++) {
            TJob& j = iM->iJobs[i];
            if (j.iState == ST_QUEUED && j.iPrio < KNetPrioPrefetch) { urgent = ETrue; break; }
        }
        iM->iLock.Signal();
        if (urgent) { iPreempted = ETrue; return ETrue; }
    }
    return EFalse;
}

TInt CWorker::Wait(TRequestStatus& aStat, TInt aSecs, TInt aWhich)
{
    TInt ticks = 0;
    for (;;) {
        TRequestStatus ts;
        iTimer.After(ts, KPollUs);
        User::WaitForRequest(aStat, ts);
        if (aStat != KRequestPending) {
            iTimer.Cancel();
            User::WaitForRequest(ts);
            AddTiming();
            return aStat.Int();
        }
        ticks++;
        TBool timeout = aSecs > 0 && ticks >= aSecs * (1000000 / KPollUs);
        if (timeout || ShouldAbort()) {
            CancelOp(aWhich);
            User::WaitForRequest(aStat);
            return timeout ? KErrTimedOut : KErrCancel;
        }
    }
}

void CWorker::CancelOp(TInt aWhich)
{
    switch (aWhich) {
    case W_RESOLVER: iRes.Cancel(); break;
    case W_SOCKET: L().iSock.CancelAll(); break;
    case W_CONN: iConn.Close(); iConnOpen = EFalse; iConnUp = EFalse; break;
    }
}

void CWorker::StopNet()
{
    DropConn();                             // the other lanes' connections end with the network
    for (TInt i = 0; i < KLanes; i++)
        if (iLanes[i].iSockOpen) { iLanes[i].iSock.Close(); iLanes[i].iSockOpen = EFalse; }
    if (iConnOpen) { iConn.Close(); iConnOpen = EFalse; }
    iConnUp = EFalse;
    for (TInt i = 0; i < KKnown; i++) iKnown[i].iHost[0] = 0;
}

_LIT(KIapOverride, "\\keytube_iap.txt");          // user file on E:, F: or C: (StorageFindUserFile)
_LIT(KIapLast, "\\Data\\KeyTube\\iap.txt");      // on the data drive (StoragePath)

TInt CWorker::ReadIntFile(const TDesC& aPath)
{
    RFile f;
    if (f.Open(iFs, aPath, EFileRead | EFileShareAny) != KErrNone) return 0;
    TBuf8<24> b;
    f.Read(b);
    f.Close();
    TLex8 lex(b);
    TInt v = 0;
    if (lex.Val(v) != KErrNone) return 0;
    return v;
}

// Access point candidates, tried in order until one starts (prompt-free). Several are tried
// because the first guess can be wrong: a saved IAP for a network that is out of range, a
// mobile-data IAP without a data plan, or the "Easy WLAN" search entry, which never starts
// without a prompt.
struct TIapList
{
    enum { KMax = 8 };
    TInt iId[KMax];
    const char* iHow[KMax];
    TInt iN;
    void Add(TInt aId, const char* aHow)
    {
        if (aId <= 0 || iN >= KMax) return;
        for (TInt i = 0; i < iN; i++) if (iId[i] == aId) return;
        iId[iN] = aId; iHow[iN] = aHow; iN++;
    }
};

struct TIapScan
{
    enum { KIds = 24 };
    TInt iLast, iLastOk; TInt iWlan[TIapList::KMax], iWlanN; TInt iOther[TIapList::KMax], iOtherN;
    TInt iIsWlan[KIds], iIsWlanN;                           // every Wi-Fi entry, the search entry too
    TBool Wlan(TInt aId) const { for (TInt i = 0; i < iIsWlanN; i++) if (iIsWlan[i] == aId) return ETrue; return EFalse; }
};

static TBool IsSearchEntry(const TDesC& aLowerName)
{
    return aLowerName.Find(_L("easy")) >= 0 || aLowerName.Find(_L("search")) >= 0;
}

static void ScanIapsL(CCommsDatabase* aDb, TIapScan& aOut)
{
    CCommsDbTableView* t = aDb->OpenTableLC(TPtrC(IAP));
    for (TInt r = t->GotoFirstRecord(); r == KErrNone; r = t->GotoNextRecord()) {
        TUint32 id = 0;
        t->ReadUintL(TPtrC(COMMDB_ID), id);
        TBuf<64> name, bearer;
        TRAPD(e1, t->ReadTextL(TPtrC(COMMDB_NAME), name));
        TRAPD(e2, t->ReadTextL(TPtrC(IAP_BEARER_TYPE), bearer));
        if (e1 != KErrNone) name.Zero();
        if (e2 != KErrNone) bearer.Zero();
        name.LowerCase();
        TBool wlan = bearer.Length() ? bearer.Find(_L("LAN")) >= 0 : name.Find(_L("wlan")) >= 0;
        if (wlan && aOut.iIsWlanN < TIapScan::KIds) aOut.iIsWlan[aOut.iIsWlanN++] = (TInt)id;
        if (name.Find(_L("mms")) >= 0 || name.Find(_L("wap")) >= 0) continue;
        if (wlan && IsSearchEntry(name)) continue;          // Easy WLAN: always prompts
        if ((TInt)id == aOut.iLast) aOut.iLastOk = (TInt)id;
        if (wlan) { if (aOut.iWlanN < TIapList::KMax) aOut.iWlan[aOut.iWlanN++] = (TInt)id; }
        else if (aOut.iOtherN < TIapList::KMax) aOut.iOther[aOut.iOtherN++] = (TInt)id;
    }
    CleanupStack::PopAndDestroy(t);
}

// Order: override file, the user's choice, the phone's active connection, the last IAP that
// worked, every saved Wi-Fi network, then the rest (mobile data). MMS/WAP entries are skipped.
// Mobile data costs money: without the setting (SetMobile) only Wi-Fi is used, also when the
// phone has a mobile connection open. An IAP that just led nowhere goes to the end of the list.
void CWorker::ListIaps(TInt aRequested, TIapList& aOut)
{
    aOut.iN = 0;
    TFileName ov;
    aOut.Add(StorageFindUserFile(iFs, KIapOverride, ov) ? ReadIntFile(ov) : 0, "override file");
    aOut.Add(aRequested, "chosen in settings");
    TIapScan sc;
    TFileName lastPath;
    StoragePath(KIapLast, lastPath);
    sc.iLast = ReadIntFile(lastPath); sc.iLastOk = 0; sc.iWlanN = 0; sc.iOtherN = 0; sc.iIsWlanN = 0;
    CCommsDatabase* db = NULL;
    TRAPD(err, db = CCommsDatabase::NewL(EDatabaseTypeIAP));
    if (err == KErrNone) {
        TRAPD(err2, ScanIapsL(db, sc));
        if (err2 != KErrNone) LogF("net: access point list read failed %d", err2);
    } else {
        LogF("net: CommDB open failed %d", err);
    }
    delete db;
    const TBool mobile = iM->iMobile;
    TUint count = 0;
    if (iConn.Open(iSs) == KErrNone) {
        if (iConn.EnumerateConnections(count) == KErrNone) {
            for (TUint i = 1; i <= count; i++) {
                TPckgBuf<TConnectionInfo> info;
                if (iConn.GetConnectionInfo(i, info) != KErrNone || info().iIapId <= 0) continue;
                if (mobile || sc.Wlan((TInt)info().iIapId)) aOut.Add((TInt)info().iIapId, "active connection");
                else LogF("net: active connection %d is not Wi-Fi, not used", (TInt)info().iIapId);
            }
        }
        iConn.Close();
    }
    if (sc.Wlan(sc.iLastOk)) aOut.Add(sc.iLastOk, "last used");
    for (TInt i = 0; i < sc.iWlanN; i++) aOut.Add(sc.iWlan[i], "saved Wi-Fi");
    if (mobile) {
        for (TInt i = 0; i < sc.iOtherN; i++) if (sc.iOther[i] == sc.iLastOk) aOut.Add(sc.iLastOk, "mobile data, last used");
        for (TInt i = 0; i < sc.iOtherN; i++) aOut.Add(sc.iOther[i], "mobile data");
    }
    TIapList bad;
    bad.iN = 0;
    TInt n = 0;
    for (TInt i = 0; i < aOut.iN; i++) {
        if (IsBad(aOut.iId[i])) { bad.Add(aOut.iId[i], "failed a moment ago"); continue; }
        aOut.iId[n] = aOut.iId[i]; aOut.iHow[n] = aOut.iHow[i]; n++;
    }
    aOut.iN = n;
    for (TInt i = 0; i < bad.iN; i++) aOut.Add(bad.iId[i], bad.iHow[i]);
}

TBool CWorker::IsBad(TInt aIap)
{
    for (TInt i = 0; i < KBad; i++) if (iBad[i].iIap == aIap && User::NTickCount() - iBad[i].iAt < 60 * 1000) return ETrue;
    return EFalse;
}
// The connection started but no server ever answered on it: the next start tries the others first.
TBool CWorker::LeadsNowhere()
{
    if (!iConnUp || iProved || iIapNow <= 0) return EFalse;
    LogF("net: IAP %d has no internet", iIapNow);
    MarkBad(iIapNow);
    return ETrue;
}
void CWorker::MarkBad(TInt aIap)
{
    TInt k = 0;
    for (TInt i = 0; i < KBad; i++) {
        if (iBad[i].iIap == aIap) { k = i; break; }
        if ((TInt)(iBad[i].iAt - iBad[k].iAt) < 0) k = i;
    }
    iBad[k].iIap = aIap; iBad[k].iAt = User::NTickCount();
}
// A server answered: this IAP is the first choice next time.
void CWorker::Proved()
{
    if (iProved || iIapNow <= 0) return;
    iProved = ETrue;
    for (TInt i = 0; i < KBad; i++) if (iBad[i].iIap == iIapNow) iBad[i].iIap = 0;
    TFileName lp;
    StoragePath(KIapLast, lp);
    iFs.MkDirAll(lp);
    RFile f;
    if (f.Replace(iFs, lp, EFileWrite) != KErrNone) return;
    TBuf8<16> b;
    b.AppendNum(iIapNow);
    f.Write(b);
    f.Close();
}

// RConnection::Open can fail with -4 (no memory) when the socket server session went bad or
// the phone is short of RAM. Reconnect the session and try again before giving up.
TInt CWorker::OpenConn()
{
    TInt err = iConn.Open(iSs);
    for (TInt i = 0; err != KErrNone && i < 2; i++) {
        LogF("net: RConnection::Open failed %d, reconnecting the socket server (try %d)", err, i + 1);
        iSs.Close();
        User::After(i == 0 ? 200000 : 1000000);
        TInt e2 = iSs.Connect();
        if (e2 != KErrNone) { LogF("net: RSocketServ::Connect failed %d", e2); err = e2; continue; }
        err = iConn.Open(iSs);
    }
    return err;
}

TInt CWorker::StartNet()
{
    iFreshConn = EFalse;
    if (iM->iDisabled) {
        // offline mode: no connection at all, so the phone never shows a connection note
        StopNet();
        iM->iOffline = 1;
        return KErrNotReady;
    }
    if (iConnUp && iConnIap == iJob->iIap) return KErrNone;
    StopNet();
    // offline: fail fast instead of starting (and maybe waiting on) a connection for every request
    if (iFailTick && !iM->iRetryNow) {
        TInt tickMs = 1;
        HAL::Get(HALData::ENanoTickPeriod, tickMs);     // microseconds per nano tick
        TUint32 ago = User::NTickCount() - iFailTick;
        if ((TInt64)ago * (tickMs > 0 ? tickMs : 1000) < (TInt64)KOfflineBackoffSecs * 1000000)
            return iFailErr ? iFailErr : KErrNotReady;
    }
    iM->iRetryNow = 0;
    TIapList list;
    ListIaps(iJob->iIap, list);
    if (list.iN == 0) {
        // never RConnection::Start() without an IAP: that may show the access point prompt
        LogF("net: offline (no %s found), retry in %d s", iM->iMobile ? "access point" : "saved Wi-Fi", KOfflineBackoffSecs);
        iFailTick = User::NTickCount();
        iFailErr = KErrNotFound;
        iM->iOffline = 1;
        return KErrNotFound;
    }
    TInt err = KErrNotFound;
    TInt iap = 0;
    const TInt tries = list.iN < KMaxStartTries ? list.iN : KMaxStartTries;
    for (TInt k = 0; k < tries; k++) {
        iap = list.iId[k];
        err = OpenConn();
        if (err != KErrNone) {
            TInt freeRam = 0;
            HAL::Get(HALData::EMemoryRAMFree, freeRam);
            LogF("net: offline (cannot open a connection: %d, phone RAM free %d KB), retry in %d s",
                err, freeRam / 1024, KOfflineBackoffSecs);
            iFailTick = User::NTickCount();
            iFailErr = err;
            iM->iOffline = 1;
            return err;
        }
        iConnOpen = ETrue;
        TRequestStatus st;
        TCommDbConnPref pref;
        LogF("net: starting connection, IAP %d (%s, %d of %d)", iap, list.iHow[k], k + 1, tries);
        pref.SetIapId(iap);
        pref.SetDialogPreference(ECommDbDialogPrefDoNotPrompt);
        iConn.Start(pref, st);
        err = Wait(st, k == 0 ? KStartSecs : KStartNextSecs, W_CONN);
        if (err == KErrNone) break;
        StopNet();
        if (err == KErrCancel) return err;     // preempted / cancelled: not an offline sign
        LogF("net: IAP %d did not start (%d)", iap, err);
        MarkBad(iap);
    }
    if (err != KErrNone) {
        LogF("net: offline (no access point started, last error %d), retry in %d s", err, KOfflineBackoffSecs);
        iFailTick = User::NTickCount();
        iFailErr = err;
        iM->iOffline = 1;
        return err;
    }
    iFailTick = 0;
    iM->iOffline = 0;
    iConnUp = ETrue;
    iConnIap = iJob->iIap;
    iFreshConn = ETrue;
    iIapNow = iap;
    iProved = EFalse;
    LogF("net: connection up, IAP %d", iap);
    return KErrNone;
}

void CWorker::Entropy(unsigned char* aBuf, size_t aLen)
{
    struct {
        TUint32 r[8];
        TUint32 fast, tick, ntick;
        TInt64 home, utc;
        TInt hal[6];
        TUint32 tid, pid, sp, heap, heapsz;
        TUint32 jitter[16];
        TUint32 timings[16];
    } e;
    Mem::FillZ(&e, sizeof e);
    for (TInt i = 0; i < 8; i++) e.r[i] = Math::Random();
    e.fast = User::FastCounter();
    e.tick = User::TickCount();
    e.ntick = User::NTickCount();
    TTime t;
    t.HomeTime(); e.home = t.Int64();
    t.UniversalTime(); e.utc = t.Int64();
    HAL::Get(HALData::EMemoryRAMFree, e.hal[0]);
    HAL::Get(HALData::EMachineUid, e.hal[1]);
    HAL::Get(HALData::ESystemTickPeriod, e.hal[2]);
    HAL::Get(HALData::ECPUSpeed, e.hal[3]);
    HAL::Get(HALData::EPowerBatteryStatus, e.hal[4]);
    HAL::Get(HALData::EDisplayState, e.hal[5]);
    e.tid = (TUint32)RThread().Id();
    e.pid = (TUint32)RProcess().Id();
    e.sp = (TUint32)&e;
    e.heap = (TUint32)L().iCtx;
    TInt biggest = 0;
    e.heapsz = (TUint32)User::Available(biggest) ^ ((TUint32)biggest << 7);
    for (TInt j = 0; j < 16; j++) {
        TUint32 a = User::FastCounter();
        if (j & 3) User::AfterHighRes(1); else User::After(0);
        e.jitter[j] = User::FastCounter() - a;
    }
    Mem::Copy(e.timings, iTimings, sizeof iTimings);
    rtls_entropy_add(L().iCtx, &e, sizeof e);

    TPtr8 out(aBuf, 0, (TInt)aLen);
    out.SetLength((TInt)aLen);
    out.FillZ();
    RRandomSession rs;
    TRAPD(err, rs.ConnectL());
    if (err == KErrNone) { err = rs.GetRandom(out); rs.Close(); }
    if (err != KErrNone) {
        for (TInt k = 0; k < (TInt)aLen; k++)
            aBuf[k] = (unsigned char)(Math::Random() ^ User::FastCounter());
    }
}

// ---------------------------------------------------------- core callbacks

static CWorker* W(void* aCtx) { return (CWorker*)aCtx; }

CWorker::TKnown* CWorker::Find(const char* aHost)
{
    TPtrC8 h((const TUint8*)aHost);
    for (TInt i = 0; i < KKnown; i++) if (iKnown[i].iHost[0] && h == TPtrC8((const TUint8*)iKnown[i].iHost)) return &iKnown[i];
    return NULL;
}
TBool CWorker::Known(const char* aHost, TInetAddr& aAddr)
{
    TKnown* k = Find(aHost);
    if (!k) return EFalse;
    if (User::NTickCount() - k->iAt > 10 * 60 * 1000) { k->iHost[0] = 0; return EFalse; }
    aAddr.SetAddress(k->iIp);
    return ETrue;
}
void CWorker::Remember(const char* aHost, TUint32 aIp)
{
    if (!aIp || Find(aHost)) return;                            // its age counts from the lookup
    TPtrC8 h((const TUint8*)aHost);
    if (h.Length() >= RTLS_HOST_MAX) return;
    TKnown& k = iKnown[iKnownN++ % KKnown];
    CopyN(k.iHost, h);
    k.iIp = aIp; k.iAt = User::NTickCount();
}

// After a failed lookup or connect: is another start of the connection worth it?
TBool CWorker::Another(TInt aAttempt, TInt aMax, TInt aErr)
{
    TBool old = !iFreshConn;
    TInt was = iIapNow;
    TBool nowhere = LeadsNowhere();
    if (aErr == KErrTimedOut || aAttempt + 1 >= aMax) { if (nowhere) StopNet(); return EFalse; }
    if (old && aAttempt == 0) { StopNet(); return ETrue; }
    if (!nowhere) return EFalse;
    StopNet();
    TIapList list;
    ListIaps(iJob->iIap, list);
    return list.iN > 0 && list.iId[0] != was && !IsBad(list.iId[0]);       // one that has not failed yet
}

static int cb_connect(void* ctx, const char* host, int port, int* oserr)
{
    CWorker* w = W(ctx);
    const TInt KMaxAddrs = 8;
    const TInt KPerAddrSecs = 8;
    const TInt KAttempts = 4;                                   // an old connection once, then other access points
    for (TInt attempt = 0; attempt < KAttempts; attempt++) {
        TInt err = w->StartNet();
        if (err == KErrCancel) return RTLS_E_CANCEL;
        if (err != KErrNone) { *oserr = err; return RTLS_E_NET; }

        TInetAddr addrs[KMaxAddrs];
        TInt n = 0;
        TBuf<RTLS_HOST_MAX> h;
        h.Copy(TPtrC8((const TUint8*)host).Left(RTLS_HOST_MAX - 1));
        if (addrs[0].Input(h) == KErrNone) {
            n = 1;
        } else if (w->Known(host, addrs[0])) {
            n = 1;
        } else {
            err = w->iRes.Open(w->iSs, KAfInet, KProtocolInetUdp, w->iConn);
            if (err == KErrNone) {
                TNameEntry ne;
                TRequestStatus st;
                w->iRes.GetByName(h, ne, st);
                err = w->Wait(st, w->Secs(KDnsSecs), W_RESOLVER);
                while (err == KErrNone && n < KMaxAddrs) {
                    TInetAddr a(ne().iAddr);
                    if (a.Family() == KAfInet) addrs[n++] = a;
                    w->iRes.Next(ne, st);
                    if (w->Wait(st, 5, W_RESOLVER) != KErrNone) break;
                }
                if (n > 0) err = KErrNone;
                w->iRes.Close();
            }
            if (err == KErrCancel) return RTLS_E_CANCEL;
            if (err == KErrNone && n == 0) err = KErrNotFound;
            if (err != KErrNone) {
                LogF("net: DNS lookup failed %d", err);
                if (w->Another(attempt, KAttempts, err)) continue;
                *oserr = err;
                return err == KErrTimedOut ? RTLS_E_TIMEOUT : RTLS_E_DNS;
            }
        }
        TInt lastErr = KErrNone;
        for (TInt i = 0; i < n; i++) {
            TInetAddr addr = addrs[i];
            addr.SetPort(port);
            err = w->L().iSock.Open(w->iSs, KAfInet, KSockStream, KProtocolInetTcp, w->iConn);
            if (err != KErrNone) { lastErr = err; break; }
            w->L().iSockOpen = ETrue;
            TRequestStatus st;
            w->L().iSock.Connect(addr, st);
            err = w->Wait(st, w->Secs(n > 1 ? KPerAddrSecs : KConnectSecs), W_SOCKET);
            if (err == KErrNone) { w->Remember(host, addr.Address()); return 0; }
            w->L().iSock.Close();
            w->L().iSockOpen = EFalse;
            w->Forget(host);
            if (err == KErrCancel) return RTLS_E_CANCEL;
            lastErr = err;
            if (w->iJob && w->iJob->iStall && err == KErrTimedOut) break;
        }
        if (w->Another(attempt, KAttempts, lastErr)) continue;
        *oserr = lastErr;
        return lastErr == KErrTimedOut ? RTLS_E_TIMEOUT : RTLS_E_CONNECT;
    }
    return RTLS_E_CONNECT;
}

static int cb_send(void* ctx, const unsigned char* buf, size_t len, int* oserr)
{
    CWorker* w = W(ctx);
    TPtrC8 p(buf, (TInt)len);
    TRequestStatus st;
    w->L().iSock.Write(p, st);
    TInt err = w->Wait(st, w->Secs(KIoSecs), W_SOCKET);
    if (err == KErrNone) return (int)len;
    *oserr = err;
    if (err == KErrCancel) return RTLS_IO_CANCEL;
    if (err == KErrTimedOut) return RTLS_IO_TIMEOUT;
    return RTLS_IO_ERR;
}

static int cb_recv(void* ctx, unsigned char* buf, size_t len, int* oserr)
{
    CWorker* w = W(ctx);
    TPtr8 p(buf, 0, (TInt)len);
    TSockXfrLength xl;
    TRequestStatus st;
    w->L().iSock.RecvOneOrMore(p, 0, st, xl);
    TInt err = w->Wait(st, w->Secs(KIoSecs), W_SOCKET);
    if (err == KErrNone) return p.Length() > 0 ? p.Length() : RTLS_IO_EOF;
    if (err == KErrEof) return RTLS_IO_EOF;
    *oserr = err;
    if (err == KErrCancel) return RTLS_IO_CANCEL;
    if (err == KErrTimedOut) return RTLS_IO_TIMEOUT;
    return RTLS_IO_ERR;
}

static void cb_close(void* ctx)
{
    CWorker* w = W(ctx);
    if (w->L().iSockOpen) { w->L().iSock.Close(); w->L().iSockOpen = EFalse; }
}

static void cb_entropy(void* ctx, unsigned char* buf, size_t len) { W(ctx)->Entropy(buf, len); }

TInt CWorker::Flush()
{
    if (iFlen > 0 && iFileOpen) {
        TInt err = iFile.Write(TPtrC8(iFbuf, iFlen));
        iFlen = 0;
        return err;
    }
    iFlen = 0;
    return KErrNone;
}

static int cb_sink(void* ctx, const unsigned char* data, size_t len)
{
    CWorker* w = W(ctx);
    TJob* j = w->iJob;
    if (!j->iPath) {   // memory mode
        if (len == 0) return 0;
        TInt need = j->iBodyLen + (TInt)len;
        if (need > w->iM->iMaxBody) return KErrOverflow;
        if (need > j->iBodyCap) {
            TInt cap = j->iBodyCap ? j->iBodyCap * 2 : 16384;
            while (cap < need) cap *= 2;
            if (j->iTotal > need && j->iTotal <= w->iM->iMaxBody && j->iBodyCap == 0)
                cap = j->iTotal;   // Content-Length known: one allocation
            TUint8* nb = (TUint8*)User::ReAlloc(j->iBody, cap);
            if (!nb) return KErrNoMemory;
            j->iBody = nb;
            j->iBodyCap = cap;
        }
        Mem::Copy(j->iBody + j->iBodyLen, data, len);
        j->iBodyLen += (TInt)len;
        return 0;
    }
    if (!w->iFileOpen) {
        w->iFs.MkDirAll(*j->iPath);
        TInt err = KErrNotFound;
        w->iAppendBase = 0;
        if (j->iAppend) {
            err = w->iFile.Open(w->iFs, *j->iPath, EFileWrite | EFileShareAny);
            if (err == KErrNone) {
                TInt pos = 0;
                err = w->iFile.Seek(ESeekEnd, pos);
                w->iAppendBase = pos;
                if (err != KErrNone) w->iFile.Close();
            }
        }
        if (err == KErrNotFound)
            err = w->iFile.Replace(w->iFs, *j->iPath, EFileWrite | EFileShareAny);
        if (err != KErrNone) return err;
        w->iFileOpen = ETrue;
        w->iFlen = 0;
    }
    while (len > 0) {
        TInt n = KFileBuf - w->iFlen;
        if (n > (TInt)len) n = (TInt)len;
        Mem::Copy(w->iFbuf + w->iFlen, data, n);
        w->iFlen += n;
        data += n;
        len -= n;
        if (w->iFlen == KFileBuf) {
            TInt err = w->Flush();
            if (err != KErrNone) return err;
        }
    }
    return 0;
}

// A gzip answer (asked for with Accept-Encoding: gzip) is unpacked here, on the worker thread, with the
// phone's own zlib. YouTube's pages are 0.2 to 2.3 MB of text and about a sixth of that packed.
static TInt Unzip(TJob* j, TInt aMax)
{
    const TUint8* p = j->iBody;
    TInt n = j->iBodyLen;
    if (n < 18 || p[0] != 0x1F || p[1] != 0x8B || p[2] != 8) return KErrNone;      // not packed
    TInt fl = p[3], at = 10;
    if (fl & 4) at += 2 + (p[10] | p[11] << 8);
    if (fl & 8) { while (at < n && p[at]) at++; at++; }
    if (fl & 16) { while (at < n && p[at]) at++; at++; }
    if (fl & 2) at += 2;
    if (at >= n - 8) return KErrCorrupt;
    TInt size = p[n - 4] | p[n - 3] << 8 | p[n - 2] << 16 | p[n - 1] << 24;       // the real length stands at the end
    if (size < 0 || size > aMax) return KErrOverflow;
    TUint8* out = (TUint8*)User::Alloc(size + 1);
    if (!out) return KErrNoMemory;
    z_stream z;
    Mem::FillZ(&z, sizeof z);
    z.next_in = (Bytef*)(p + at); z.avail_in = n - at;
    z.next_out = out; z.avail_out = size + 1;
    TInt e = inflateInit2(&z, -15);
    if (e == Z_OK) { e = inflate(&z, Z_FINISH); inflateEnd(&z); }
    if (e != Z_STREAM_END || (TInt)z.total_out != size) { User::Free(out); return e == Z_MEM_ERROR ? KErrNoMemory : KErrCorrupt; }
    User::Free(j->iBody);
    j->iBody = out; j->iBodyLen = size; j->iBodyCap = size + 1;
    return KErrNone;
}

static int cb_progress(void* ctx, int phase, long done, long total)
{
    CWorker* w = W(ctx);
    TJob* j = w->iJob;
    j->iDone = (TInt)done;
    j->iTotal = (TInt)total;
    (void)phase;
    return w->ShouldAbort();
}

static void cb_log(void* ctx, const char* line)
{
    CWorker* w = W(ctx);
    if (w->iTlsAt && !w->iTlsMs) w->iTlsMs = (TInt)(User::NTickCount() - w->iTlsAt);     // the first line after the handshake
    if (StrStr(line, "reused")) w->iSawReuse = ETrue;
    if (StrStr(line, "new connection")) { w->iSawReuse = EFalse; w->iTlsAt = User::NTickCount(); w->iTlsMs = 0; }
}

void CWorker::SetupIo()
{
    Mem::FillZ(&iIo, sizeof iIo);
    iIo.ctx = this;
    iIo.connect = cb_connect;
    iIo.send = cb_send;
    iIo.recv = cb_recv;
    iIo.close = cb_close;
    iIo.entropy = cb_entropy;
    iIo.sink = cb_sink;
    iIo.progress = cb_progress;
    iIo.log = cb_log;
}

void CWorker::DropConn()
{
    TInt now = iL;                          // closing goes through cb_close, which uses the current lane
    for (iL = 0; iL < KLanes; iL++)
        if (L().iCtx && rtls_idle(L().iCtx)) rtls_drop(L().iCtx, &iIo);
    iL = now;
}

static const char* Host(const char* aUrl, char* aBuf, TInt aCap)
{
    const char* p = StrStr(aUrl, "://");
    p = p ? p + 3 : aUrl;
    TInt i = 0;
    while (p[i] && p[i] != '/' && i + 1 < aCap) { aBuf[i] = p[i]; i++; }
    aBuf[i] = 0;
    return aBuf;
}

// the lane that last talked to this server, else the one unused for longest
void CWorker::PickLane(const char* aUrl)
{
    char host[RTLS_HOST_MAX];
    Host(aUrl, host, sizeof host);
    TPtrC8 h((const TUint8*)host);
    TInt best = 0;
    for (TInt i = 0; i < KLanes; i++) {
        if (h == TPtrC8((const TUint8*)iLanes[i].iHost)) { best = i; break; }
        if (iLanes[i].iUse < iLanes[best].iUse) best = i;
    }
    iL = best;
    CopyN(L().iHost, h);
    L().iUse = ++iLaneClock;
}

// A gzip file is replaced by what it holds; any other file stays as it is.
TInt CWorker::UnzipFile(const TDesC& aPath)
{
    RFile in, out;
    TInt e = in.Open(iFs, aPath, EFileRead | EFileShareAny);
    if (e != KErrNone) return e;
    TPtr8 ip(iFbuf, KFileBuf);
    e = in.Read(ip);
    const TUint8* p = iFbuf;
    if (e != KErrNone || ip.Length() < 18 || p[0] != 0x1F || p[1] != 0x8B || p[2] != 8 || (p[3] & 0x16)) { in.Close(); return e; }
    TInt at = 10;
    if (p[3] & 8) { while (at < ip.Length() && p[at]) at++; at++; }
    TFileName tmp(aPath);
    tmp.Append('z');
    TUint8* ob = (TUint8*)User::Alloc(KFileBuf);
    if (!ob) { in.Close(); return KErrNoMemory; }
    e = out.Replace(iFs, tmp, EFileWrite);
    z_stream z;
    Mem::FillZ(&z, sizeof z);
    TBool open = e == KErrNone && inflateInit2(&z, -15) == Z_OK, end = EFalse;
    if (e == KErrNone && !open) e = KErrNoMemory;
    z.next_in = (Bytef*)(iFbuf + at); z.avail_in = ip.Length() > at ? ip.Length() - at : 0;
    while (e == KErrNone && !end) {
        if (!z.avail_in) {
            e = in.Read(ip);
            if (e == KErrNone && !ip.Length()) e = KErrEof;
            if (e != KErrNone) break;
            z.next_in = (Bytef*)iFbuf; z.avail_in = ip.Length();
        }
        z.next_out = ob; z.avail_out = KFileBuf;
        TInt r = inflate(&z, Z_NO_FLUSH);
        if (r != Z_OK && r != Z_STREAM_END) { e = KErrCorrupt; break; }
        end = r == Z_STREAM_END;
        e = out.Write(TPtrC8(ob, KFileBuf - z.avail_out));
    }
    if (open) inflateEnd(&z);
    in.Close();
    if (e == KErrNone) e = out.Flush();
    out.Close();
    User::Free(ob);
    if (e == KErrNone) e = iFs.Replace(tmp, aPath);
    if (e != KErrNone) iFs.Delete(tmp);
    return e;
}

void CWorker::RunJob(TJob* aJob)
{
    iJob = aJob;
    PickLane(aJob->iUrl);
    iFileOpen = EFalse;
    iFlen = 0;
    iPreempted = EFalse;
    iSawReuse = EFalse;
    iTlsAt = 0; iTlsMs = 0;
    TInt wire = 0, unz = 0; const char* conn = "";
    aJob->iBodyLen = 0;
    aJob->iDone = 0;
    aJob->iTotal = -1;
    aJob->iHeadSeq = -1;
    aJob->iKeep = 4;
    if (!iConnUp || iConnIap != aJob->iIap) DropConn();

    TTime now;
    now.UniversalTime();
    TDateTime dt = now.DateTime();
    unsigned long days = rtls_days_from_civil(dt.Year(), (TInt)dt.Month() + 1, dt.Day() + 1);
    unsigned long secs = dt.Hour() * 3600 + dt.Minute() * 60 + dt.Second();

    rtls_result* res = (rtls_result*)User::Alloc(sizeof(rtls_result));
    TInt code;
    TInt ms = 0;
    if (!res) {
        code = RTLS_E_NOMEM;
    } else {
        TTime t0, t1;
        t0.UniversalTime();
        rtls_req req;
        Mem::FillZ(&req, sizeof req);
        req.headers = aJob->iHeaders;
        req.body = aJob->iPost;
        req.body_len = (size_t)aJob->iPostLen;
        req.method = aJob->iPost ? "POST" : "GET";
        code = rtls_request(L().iCtx, aJob->iUrl, &req, &iIo, days, secs, res);
        t1.UniversalTime();
        ms = (TInt)(t1.MicroSecondsFrom(t0).Int64() / 1000);
    }
    TInt ferr = KErrNone;
    if (aJob->iPath) {
        if (code == RTLS_OK) {
            if (!iFileOpen) { unsigned char z = 0; ferr = cb_sink(this, &z, 0); }
            if (ferr == KErrNone) ferr = Flush();
            if (ferr == KErrNone && iFileOpen) ferr = iFile.Flush();
        }
        if (iFileOpen) {
            if (code != RTLS_OK && aJob->iAppend) { iFlen = 0; iFile.SetSize(iAppendBase); }
            iFile.Close();
            iFileOpen = EFalse;
        }
        if (code == RTLS_OK && ferr != KErrNone) { code = RTLS_E_WRITE; }
        if (code == RTLS_OK && res && aJob->iRangeFrom > 0 && res->http_status == 200) {
            // server ignored the Range and sent the whole file: undo the append
            RFile f;
            if (aJob->iAppend && f.Open(iFs, *aJob->iPath, EFileWrite | EFileShareAny) == KErrNone) {
                f.SetSize(iAppendBase);
                f.Close();
            }
            code = KNetErrRangeIgnored;
        }
        if (code == RTLS_OK && !aJob->iAppend) {
            TInt e = UnzipFile(*aJob->iPath);
            if (e != KErrNone) { LogF("net: unpacking a file failed %d", e); code = RTLS_E_WRITE; }
        }
        if (code != RTLS_OK && !aJob->iAppend) iFs.Delete(*aJob->iPath);
    }
    if (res) {
        aJob->iHttp = res->http_status;
        if (res->code == RTLS_E_HTTP && res->http_status) aJob->iHttp = res->http_status;
        aJob->iDone = (TInt)res->bytes;
        aJob->iHeadSeq = (TInt)res->head_seq;
        aJob->iKeep = res->keep;
        if (res->redirects > 0 && code == RTLS_OK && !aJob->iPath) {
            User::Free(aJob->iMoved);
            aJob->iMoved = (char*)User::Alloc(RTLS_URL_MAX);
            if (aJob->iMoved && !rtls_last_url(L().iCtx, aJob->iMoved, RTLS_URL_MAX)) { User::Free(aJob->iMoved); aJob->iMoved = NULL; }
        }
        conn = res->keep == 0 ? "kept" : res->keep == 1 ? "server closes" : res->keep == 2 ? "no length" : res->keep == 3 ? "extra bytes" : "dropped";
        if (res->stale) conn = "old one was closed";
        else if (res->resumed) conn = res->keep == 1 ? "server closes, resumed" : "kept, resumed";
        User::Free(res);
    }
    wire = aJob->iDone;
    if (code == RTLS_OK && !aJob->iPath && aJob->iBodyLen > 2 && aJob->iBody[0] == 0x1F && aJob->iBody[1] == 0x8B) {
        TUint32 t = User::NTickCount();
        TInt e = Unzip(aJob, iM->iMaxBody);
        unz = (TInt)(User::NTickCount() - t);
        if (e != KErrNone) { LogF("net: id %d unpacking failed %d, %d bytes", aJob->iId, e, aJob->iBodyLen); code = e == KErrNoMemory ? RTLS_E_NOMEM : RTLS_E_PROTO; aJob->iBodyLen = 0; }
        else aJob->iDone = aJob->iBodyLen;
    }
    if (code == RTLS_E_CANCEL && aJob->iCut && !aJob->iCancel) code = KNetErrCut;
    aJob->iErr = code;
    aJob->iMs = ms;
    aJob->iReused = iSawReuse;
    if (code == RTLS_E_TIMEOUT && aJob->iStall) code = aJob->iErr = KNetErrStalled;       // only this connection is given up
    else if (code == RTLS_E_IO || code == RTLS_E_TIMEOUT || code == RTLS_E_NET) { LeadsNowhere(); DropConn(); StopNet(); }
    if (aJob->iHttp > 0) Proved();

    char host[64];
    if (aJob->iPrio == KNetPrioThumb) {
        // thumbnails: one summary line per 20 (they come in bursts)
        iThumbN++;
        iThumbMs += ms;
        if (code != RTLS_OK) iThumbErr++;
        if (iThumbN % 20 == 0)
            LogF("net: thumbs %d done, %d failed, avg %d ms (last id %d err %d http %d)", iThumbN, iThumbErr,
                iThumbMs / 20, aJob->iId, code, aJob->iHttp);
        if (iThumbN % 20 == 0) iThumbMs = 0;
    } else if (!(code == RTLS_E_NET && iM->iOffline)) {     // offline: StartNet said it once
        TBuf8<48> pk;
        if (wire != aJob->iDone) pk.Format(_L8(" (%d packed, %d ms to unpack)"), wire, unz);
        LogF("net: id %d prio %d %s %s -> err %d http %d bytes %d%S ms %d %s, handshake %d ms, %s%s", aJob->iId, aJob->iPrio,
            aJob->iPost ? "POST" : "GET", Host(aJob->iUrl, host, sizeof host), code, aJob->iHttp,
            aJob->iDone, &pk, ms, iSawReuse ? "reused" : "new-conn", iTlsMs, conn, iPreempted ? " PREEMPTED" : "");
    }

    iM->iLock.Wait();
    if (code == RTLS_E_CANCEL && iPreempted && !aJob->iCancel) {
        aJob->iRetries++;
        aJob->iBodyLen = 0;
        aJob->iState = ST_QUEUED;     // run again after the urgent ones
    } else {
        aJob->iState = ST_DELIVER;
    }
    iM->iLock.Signal();
    iJob = NULL;
}

static TJob* NextQueued(TNetImpl* aM)
{
    TJob* best = NULL;
    aM->iLock.Wait();
    for (TInt i = 0; i < KMaxJobs; i++) {
        TJob* j = &aM->iJobs[i];
        if (j->iState != ST_QUEUED) continue;
        if (!best || j->iPrio < best->iPrio || (j->iPrio == best->iPrio && j->iId < best->iId))
            best = j;
    }
    if (best) best->iState = ST_RUNNING;
    aM->iLock.Signal();
    return best;
}

// frees worker-heap bodies of delivered jobs and hands the slot back
static void Sweep(TNetImpl* aM)
{
    aM->iLock.Wait();
    for (TInt i = 0; i < KMaxJobs; i++) {
        TJob* j = &aM->iJobs[i];
        if (j->iState == ST_RELEASE) {
            User::Free(j->iBody);
            User::Free(j->iMoved); j->iMoved = NULL;
            j->iBody = NULL; j->iBodyLen = 0; j->iBodyCap = 0;
            j->iState = ST_FREE;
        }
    }
    aM->iLock.Signal();
}

static void SignalUi(TNetImpl* aM, TRequestStatus* aStat)
{
    if (!aM->iSignalled) {
        aM->iSignalled = 1;
        aM->iUi.RequestComplete(aStat, KErrNone);
    }
}

struct TWorkerArg { TNetImpl* iM; TRequestStatus* iStat; };

static TInt WorkerMain(TAny* aArg)
{
    TWorkerArg arg = *(TWorkerArg*)aArg;
    TNetImpl* m = arg.iM;
    CTrapCleanup* cleanup = CTrapCleanup::New();
    TAny* room = User::AllocZ(sizeof(CWorker));             // zeros first, then the constructors: never the other way round
    if (!cleanup || !room) return KErrNoMemory;
    CWorker* w = new (room) CWorker;
    w->iM = m;
    TInt err = w->iFs.Connect();
    if (err == KErrNone) err = w->iSs.Connect();
    if (err == KErrNone) err = w->iTimer.CreateLocal();
    w->iFbuf = (TUint8*)User::Alloc(KFileBuf);
    if (!w->iFbuf && err == KErrNone) err = KErrNoMemory;
    for (TInt i = 0; i < KLanes; i++) {
        rtls_ctx* c = (rtls_ctx*)User::AllocZ(rtls_ctx_size());
        w->iLanes[i].iCtx = c;
        if (c) rtls_init(c);
        else if (err == KErrNone) err = KErrNoMemory;
    }
    if (err == KErrNone) {
        w->SetupIo();
        for (TInt i = 0; i < KLanes; i++) {
            TUint32 seed[4] = { User::FastCounter(), Math::Random(), User::TickCount(), (TUint32)w };
            rtls_entropy_add(w->iLanes[i].iCtx, seed, sizeof seed);
        }
        LogF("net: worker up, %d connections of %d bytes", KLanes, (TInt)rtls_ctx_size());
    } else {
        LogF("net: worker start failed %d", err);
    }
    for (;;) {
        Sweep(m);
        if (m->iQuit) break;
        if (m->iDropNow) { m->iDropNow = 0; if (w->iConnUp) { w->DropConn(); w->StopNet(); LogLine("net: connection closed, the next request starts a new one"); } }
        TJob* j = NextQueued(m);
        if (!j) {
            if (m->iDropReq) { m->iDropReq = 0; w->DropConn(); w->StopNet(); LogLine("net: idle, connection closed"); continue; }
            m->iSem.Wait();
            continue;
        }
        if (err != KErrNone) {
            j->iErr = RTLS_E_NOMEM;
            m->iLock.Wait(); j->iState = ST_DELIVER; m->iLock.Signal();
        } else if (j->iCancel) {
            j->iErr = RTLS_E_CANCEL;
            m->iLock.Wait(); j->iState = ST_DELIVER; m->iLock.Signal();
        } else {
            w->RunJob(j);
        }
        SignalUi(m, arg.iStat);
    }
    // shutdown: free every body
    for (TInt i = 0; i < KMaxJobs; i++) { User::Free(m->iJobs[i].iBody); m->iJobs[i].iBody = NULL; }
    w->DropConn();
    w->StopNet();
    w->iSs.Close();
    w->iTimer.Close();
    w->iFs.Close();
    for (TInt i = 0; i < KLanes; i++) User::Free(w->iLanes[i].iCtx);
    User::Free(w->iFbuf);
    w->~CWorker();
    User::Free(room);
    delete cleanup;
    return KErrNone;
}

// ------------------------------------------------------------------ CNet (UI thread)

static TWorkerArg g_arg;   // read once by the worker at start

CNet* CNet::NewL(MNetObserver& aObserver)
{
    CNet* self = new (ELeave) CNet(aObserver);
    CleanupStack::PushL(self);
    self->ConstructL();
    CleanupStack::Pop(self);
    return self;
}

CNet::CNet(MNetObserver& aObserver) : CActive(EPriorityStandard), iObserver(aObserver) {}

void CNet::ConstructL()
{
    iImpl = (TNetImpl*)User::AllocL(sizeof(TNetImpl));
    Mem::FillZ(iImpl, sizeof(TNetImpl));
    iImpl->iNextId = 1;
    iImpl->iMaxBody = KNetMaxMemBody;
    iImpl->iOwner = this;
    User::LeaveIfError(iImpl->iLock.CreateLocal());
    User::LeaveIfError(iImpl->iSem.CreateLocal(0));
    User::LeaveIfError(iImpl->iUi.Open(RThread().Id()));
    CActiveScheduler::Add(this);
    iStatus = KRequestPending;
    SetActive();
    iImpl->iWatch = new (ELeave) CNetWatch(*this, iImpl->iThread);
    User::LeaveIfError(StartWorker());
}

TInt CNet::StartWorker()
{
    g_arg.iM = iImpl;
    g_arg.iStat = &iStatus;
    TBuf<24> name;
    name.Format(_L("KeyTubeNet%x"), ((TInt)User::FastCounter() + iImpl->iCrashes) & 0xffff);
    TInt err = iImpl->iThread.Create(name, WorkerMain, KWorkerStack, KWorkerHeapMin, KWorkerHeapMax, &g_arg, EOwnerProcess);
    if (err != KErrNone) return err;
    iImpl->iThread.SetPriority(EPriorityLess);
    iImpl->iWatch->Watch();
    iImpl->iThread.Resume();
    iImpl->iThreadUp = ETrue;
    return KErrNone;
}

// The worker thread ended by itself. Its request gets an error, everything that waits goes on with a new thread.
void CNet::WorkerGone()
{
    TExitCategoryName cat = iImpl->iThread.ExitCategory();
    TBuf8<32> c8;
    c8.Copy(cat);
    LogF("net: the network thread ended: type %d %S %d (%d)", (TInt)iImpl->iThread.ExitType(), &c8, iImpl->iThread.ExitReason(), iImpl->iCrashes + 1);
    iImpl->iThread.Close();
    iImpl->iThreadUp = EFalse;
    iImpl->iCrashes++;
    iImpl->iLock.Close();                               // the thread may have held it
    TInt err = iImpl->iLock.CreateLocal();
    if (err != KErrNone) { LogF("net: no new lock %d", err); return; }
    TBool again = iImpl->iCrashes < KMaxCrashes;
    FailLost(!again);
    WakeUi();                                           // before the new thread runs: it signals by itself
    err = again ? StartWorker() : KErrDied;
    if (err != KErrNone) { LogF("net: no new network thread %d", err); FailLost(ETrue); WakeUi(); }
}

void CNet::WakeUi()                                     // UI thread, only while no worker runs
{
    if (iStatus != KRequestPending) return;
    iImpl->iSignalled = 1;
    TRequestStatus* s = &iStatus;
    User::RequestComplete(s, KErrNone);
}

// Bodies lay on the dead thread's heap and are gone with it.
void CNet::FailLost(TBool aQueuedToo)
{
    for (TInt i = 0; i < KMaxJobs; i++) {
        TJob& j = iImpl->iJobs[i];
        TInt st = j.iState;
        if (st != ST_RUNNING && st != ST_DELIVER && st != ST_RELEASE && !(aQueuedToo && st == ST_QUEUED)) continue;
        j.iBody = NULL; j.iBodyLen = 0; j.iBodyCap = 0; j.iMoved = NULL;
        if (st == ST_RELEASE) { j.iState = ST_FREE; continue; }
        j.iErr = RTLS_E_IO; j.iHttp = 0;
        j.iState = ST_DELIVER;
    }
}

CNet::~CNet()
{
    if (iImpl) {
        delete iImpl->iWatch;
        if (iImpl->iThreadUp) {
            iImpl->iQuit = 1;
            for (TInt i = 0; i < KMaxJobs; i++) iImpl->iJobs[i].iCancel = 1;
            iImpl->iSem.Signal();
            // wait for the worker, at most 3 s: a connection start that hangs must not keep the
            // app from closing (Exit), so then the worker is ended
            TRequestStatus st;
            iImpl->iThread.Logon(st);
            RTimer t;
            if (t.CreateLocal() == KErrNone) {
                TRequestStatus ts;
                t.After(ts, 3000000);
                User::WaitForRequest(st, ts);
                if (st == KRequestPending) {
                    LogLine("net: worker did not stop in 3 s, ending it");
                    iImpl->iThread.Kill(KErrCancel);
                    User::WaitForRequest(st);          // (ts has completed: its signal is used)
                } else {
                    t.Cancel();
                    User::WaitForRequest(ts);
                }
                t.Close();
            } else {
                User::WaitForRequest(st);
            }
            iImpl->iThread.Close();
        }
        for (TInt i = 0; i < KMaxJobs; i++) {
            TJob& j = iImpl->iJobs[i];
            User::Free(j.iUrl); User::Free(j.iHeaders); User::Free(j.iPost); delete j.iPath;
        }
        iImpl->iUi.Close();
        iImpl->iSem.Close();
        iImpl->iLock.Close();
        User::Free(iImpl);
    }
    CActive::Cancel();
}

void CNet::DoCancel()
{
    // the worker may still complete iStatus: it is already gone (joined) or never signals again
    if (iStatus == KRequestPending) {
        TRequestStatus* s = &iStatus;
        User::RequestComplete(s, KErrCancel);
    }
}

static void FreeJobBufs(TJob& j)
{
    User::Free(j.iUrl); j.iUrl = NULL;
    User::Free(j.iHeaders); j.iHeaders = NULL;
    User::Free(j.iPost); j.iPost = NULL;
    delete j.iPath; j.iPath = NULL;
}

void CNet::RunL()
{
    // re-arm FIRST, then clear the flag: the worker may signal again at any time after that
    
    iStatus = KRequestPending;
    SetActive();
    iImpl->iSignalled = 0;
    for (;;) {
        TJob* j = NULL;
        iImpl->iLock.Wait();
        for (TInt i = 0; i < KMaxJobs; i++) {
            TJob* c = &iImpl->iJobs[i];
            if (c->iState == ST_DELIVER && (!j || c->iId < j->iId)) j = c;
        }
        iImpl->iLock.Signal();
        if (!j) break;
        if (!j->iCancel) {
            iImpl->iLastMs = j->iMs;
            iImpl->iLastHead = j->iHeadSeq;
            iImpl->iLastKeep = j->iKeep;
            iImpl->iLastUrl = j->iMoved;
            iImpl->iLastReused = j->iReused;
            TPtrC8 body(j->iBody ? j->iBody : (const TUint8*)"", j->iBodyLen);
            TRAP_IGNORE(iObserver.NetDone(j->iId, j->iErr, j->iHttp, body));   // a leave must not reach the scheduler
        }
        FreeJobBufs(*j);
        iImpl->iLock.Wait();
        j->iState = ST_RELEASE;
        iImpl->iLock.Signal();
        if (!iImpl->iThreadUp) j->iState = ST_FREE;     // no worker any more
        iImpl->iSem.Signal();   // worker sweeps the slot
    }
}

TInt CNet::Queue(const TDesC8& aUrl, const TDesC8& aHeaders, const TDesC8* aBody,
    const TDesC* aPath, TBool aAppend, TInt aPrio, TInt aRangeFrom, TInt aStallSecs)
{
    if (!iImpl->iThreadUp) return KErrDied;
    if (aUrl.Length() >= RTLS_URL_MAX || aUrl.Length() == 0) return KErrArgument;
    if (aHeaders.Length() > KMaxHeaders || (aBody && aBody->Length() > KMaxPostBody)) return KErrTooBig;
    TJob* j = NULL;
    iImpl->iLock.Wait();
    for (TInt i = 0; i < KMaxJobs; i++)
        if (iImpl->iJobs[i].iState == ST_FREE) { j = &iImpl->iJobs[i]; break; }
    if (j) j->iState = ST_RELEASE + 1;   // reserved, invisible to the worker
    iImpl->iLock.Signal();
    if (!j) return KErrOverflow;
    // slot is ours: worker ignores states it does not know
    Mem::FillZ(j, sizeof *j);
    j->iState = ST_RELEASE + 1;
    TInt rl = aRangeFrom > 0 ? 40 : 0;
    j->iUrl = (char*)User::Alloc(aUrl.Length() + 1);
    j->iHeaders = (char*)User::Alloc(aHeaders.Length() + rl + 3);
    if (aBody && aBody->Length() > 0) {
        j->iPost = (TUint8*)User::Alloc(aBody->Length());
        j->iPostLen = aBody->Length();
    } else if (aBody) {
        j->iPost = (TUint8*)User::Alloc(1);   // POST with an empty body
    }
    if (aPath) j->iPath = new TFileName;
    if (!j->iUrl || !j->iHeaders || (aBody && !j->iPost) || (aPath && !j->iPath)) {
        FreeJobBufs(*j);
        iImpl->iLock.Wait(); j->iState = ST_FREE; iImpl->iLock.Signal();
        return KErrNoMemory;
    }
    CopyN(j->iUrl, aUrl);
    CopyN(j->iHeaders, aHeaders);
    if (aRangeFrom > 0) {
        TBuf8<48> r;
        if (aHeaders.Length() > 0) r.Append(_L8("\r\n"));
        r.Append(_L8("Range: bytes="));
        r.AppendNum(aRangeFrom);
        r.Append(_L8("-"));
        Mem::Copy(j->iHeaders + aHeaders.Length(), r.Ptr(), r.Length());
        j->iHeaders[aHeaders.Length() + r.Length()] = 0;
    }
    if (aBody && aBody->Length() > 0) Mem::Copy(j->iPost, aBody->Ptr(), aBody->Length());
    if (aPath) *j->iPath = *aPath;
    j->iAppend = aAppend;
    j->iRangeFrom = aRangeFrom;
    j->iPrio = aPrio;
    j->iCut = EFalse;
    j->iStall = aStallSecs;
    j->iIap = iImpl->iIap;
    j->iTotal = -1;
    iImpl->iLock.Wait();
    j->iId = iImpl->iNextId++;
    TInt id = j->iId;
    j->iState = ST_QUEUED;
    iImpl->iLock.Signal();
    iImpl->iSem.Signal();
    return id;
}

void CNet::DropIdleConn()
{
    if (Pending() > 0) return;
    iImpl->iDropReq = 1;
    iImpl->iSem.Signal();
}

TInt CNet::Get(const TDesC8& aUrl, const TDesC8& aHeaders, TInt aPrio, TInt aStallSecs)
{ return Queue(aUrl, aHeaders, NULL, NULL, EFalse, aPrio, 0, aStallSecs); }

TInt CNet::Post(const TDesC8& aUrl, const TDesC8& aHeaders, const TDesC8& aBody, TInt aPrio)
{ return Queue(aUrl, aHeaders, &aBody, NULL, EFalse, aPrio, 0); }

TInt CNet::GetToFile(const TDesC8& aUrl, const TDesC8& aHeaders, const TDesC& aPath,
    TBool aAppend, TInt aPrio, TInt aRangeFrom)
{ return Queue(aUrl, aHeaders, NULL, &aPath, aAppend, aPrio, aRangeFrom); }

TInt CNet::GetThumb(const TDesC8& aUrl)
{ return Get(aUrl, KNullDesC8, KNetPrioThumb); }

void CNet::Cancel(TInt aId)
{
    iImpl->iLock.Wait();
    for (TInt i = 0; i < KMaxJobs; i++) {
        TJob& j = iImpl->iJobs[i];
        if (j.iId != aId) continue;
        if (j.iState == ST_QUEUED) {
            FreeJobBufs(j);
            j.iState = ST_FREE;          // never ran: nothing for the worker to free
        } else if (j.iState == ST_RUNNING || j.iState == ST_DELIVER) {
            j.iCancel = 1;               // suppressed on delivery
        }
        break;
    }
    iImpl->iLock.Signal();
}

void CNet::CancelAll(TInt aMaxPrio)
{
    TInt ids[KMaxJobs];
    TInt n = 0;
    iImpl->iLock.Wait();
    for (TInt i = 0; i < KMaxJobs; i++) {
        TJob& j = iImpl->iJobs[i];
        if ((j.iState == ST_QUEUED || j.iState == ST_RUNNING || j.iState == ST_DELIVER) && j.iPrio >= aMaxPrio)
            ids[n++] = j.iId;
    }
    iImpl->iLock.Signal();
    for (TInt k = 0; k < n; k++) Cancel(ids[k]);
}

TInt CNet::Progress(TInt aId, TInt& aDone, TInt& aTotal)
{
    TInt r = KErrNotFound;
    iImpl->iLock.Wait();
    for (TInt i = 0; i < KMaxJobs; i++) {
        TJob& j = iImpl->iJobs[i];
        if (j.iId == aId && j.iState != ST_FREE) { aDone = j.iDone; aTotal = j.iTotal; r = KErrNone; break; }
    }
    iImpl->iLock.Signal();
    return r;
}

void CNet::SetIap(TInt aIap) { iImpl->iIap = aIap; }
void CNet::SetMaxBody(TInt aBytes) { iImpl->iMaxBody = aBytes; }
TPtrC8 CNet::LastUrl() const { return iImpl->iLastUrl ? TPtrC8((const TUint8*)iImpl->iLastUrl) : TPtrC8(); }
TInt CNet::LastKeep() const { return iImpl->iLastKeep; }
TInt CNet::LastHeadSeq() const { return iImpl->iLastHead; }
TInt CNet::LastMs() const { return iImpl->iLastMs; }
TBool CNet::LastReused() const { return iImpl->iLastReused; }
void CNet::SetMobile(TBool aOn)
{
    if (!iImpl->iMobile == !aOn) return;
    iImpl->iMobile = aOn ? 1 : 0;
    iImpl->iRetryNow = 1;
    iImpl->iOffline = 0;
    if (!aOn) { iImpl->iDropNow = 1; iImpl->iSem.Signal(); }        // it may be mobile data that is open now
}
TBool CNet::Offline() const { return iImpl->iOffline != 0 || iImpl->iDisabled != 0; }
void CNet::SetPrio(TInt aId, TInt aPrio)
{
    iImpl->iLock.Wait();
    for (TInt i = 0; i < KMaxJobs; i++) {
        TJob& j = iImpl->iJobs[i];
        if (j.iId == aId && (j.iState == ST_QUEUED || j.iState == ST_RUNNING)) j.iPrio = aPrio;
    }
    iImpl->iLock.Signal();
}
TBool CNet::Cut(TInt aId)
{
    TBool ok = EFalse;
    iImpl->iLock.Wait();
    for (TInt i = 0; i < KMaxJobs; i++) {
        TJob& j = iImpl->iJobs[i];
        if (j.iId == aId && j.iState == ST_RUNNING) { j.iCut = ETrue; ok = ETrue; }
    }
    iImpl->iLock.Signal();
    return ok;
}
void CNet::Reconnect() { iImpl->iDropNow = 1; iImpl->iSem.Signal(); }
void CNet::RetryNow() { if (iImpl->iDisabled) return; iImpl->iRetryNow = 1; iImpl->iOffline = 0; }
void CNet::SetDisabled(TBool aOff)
{
    iImpl->iDisabled = aOff ? 1 : 0;
    if (!aOff) { iImpl->iRetryNow = 1; iImpl->iOffline = 0; }   // back online: try at once
}
TBool CNet::Disabled() const { return iImpl->iDisabled != 0; }

TInt CNet::Pending() const
{
    TInt n = 0;
    iImpl->iLock.Wait();
    for (TInt i = 0; i < KMaxJobs; i++) {
        TInt st = iImpl->iJobs[i].iState;
        if (st == ST_QUEUED || st == ST_RUNNING || st == ST_DELIVER) n++;
    }
    iImpl->iLock.Signal();
    return n;
}
