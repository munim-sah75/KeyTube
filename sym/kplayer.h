// kplayer: plays one YouTube video on the phone without the system player.
// UI thread: fetches the pieces of the two streams (H.264, AAC), parses them, shows the pictures.
// Sound thread: AAC -> PCM -> CMdaAudioOutputStream; its position is the clock.
// Picture thread: H.264 -> RGB pictures in a small ring.
#ifndef KT_KPLAYER_H
#define KT_KPLAYER_H
#include <e32base.h>
#include <e32std.h>
#include <fbs.h>
#include <mdaaudiooutputstream.h>
#include <mda/common/audio.h>
#include "net.h"
#include "mp4.h"
#include "live.h"
#include "ytv.h"
#include "ui.h"
#include "e72codec.h"

struct TFrag { TUint8* iData; TInt iLen; yt::Vec<yt::Mp4Sample> iS; yt::Mp4Track iT; TInt iStartMs, iEndMs; TInt iGen;
               TFrag() : iData(NULL), iLen(0), iStartMs(0), iEndMs(0), iGen(0) {} ~TFrag() { User::Free(iData); } };

struct TPic { TUint8* iBuf; volatile TInt iMs, iW, iH, iGen, iFull; };

struct TStream
{
    yt::Str iUrl, iUrl0;            // iUrl0: as YouTube gave it, when iUrl is the server it sent us to
    TInt iMoved, iStalls;           // 0 not redirected, 1 iUrl is the new server, 2 that one failed; stalls in a row
    yt::Str iHead;                  // ftyp + moov + sidx
    yt::Mp4Index iIndex;
    yt::Mp4Track iTrack;            // from the head: codec data
    TInt iNext;                     // next fragment to fetch
    yt::Str iPart;                  // begin of a fragment (or of the head) from a download that broke off
    TBool iBig;                     // the running request has several pieces: none can be used before all of it is here
    TInt iPartAt, iFrom;            // its place in the file; first byte of the running request
    TInt iCount, iBytes;            // fragments in the running request, bytes asked for
    TInt iReq, iPrio, iTries, iHeadLen;    // running request, failures in a row, bytes asked for the head
    TBool iReady;
    RPointerArray<TFrag> iQ;        // fetched, not yet taken by the decoder (guarded by iLock)
    TInt iTakenEndMs;               // end of the fragment the decoder took last
    TInt64 iOff; TBool iOffOk; TInt iEnd;   // live: subtracted from the channel's own times (ms); end of the newest piece
    TInt iHeldS, iHeldE;            // times of the fragment the decoder holds now (0,0: none); under iLock
};

class MKPlayerObserver { public: virtual void PlayerPicture() = 0; };

class CKPlayer : public CBase, public MMdaAudioOutputStreamCallback
{
public:
    static CKPlayer* NewL(MKPlayerObserver& aObs, TBool a32bit);
    ~CKPlayer();
    void SetNet(CNet* aNet) { iNet = aNet; }
    void Play(const yt::VFormat& aV, const yt::VFormat& aA, const yt::Str& aUa, TInt aStartMs);
    // live: aV and aA with addresses = numbered pieces first, aHls as the second way; else aHls only
    void PlayLive(const yt::VFormat& aV, const yt::VFormat& aA, const yt::Str& aHls, const yt::Str& aUa, TInt aMaxH);
    void SoundOnly(TBool aOn);
    void FrameRate(TInt aMode) { iRateMode = aMode; iHalf = aMode == 2; }
    void Pause(TBool aOn);
    void Seek(TInt aMs);
    void Stop();
    void SetVolume(TInt aVol) { iVol = aVol; iVolSet = ETrue; }
    void Get(kt::PlayInfo& aOut);
    void SetPictureSize(TInt aW, TInt aH);     // size pictures are made for; 0 = not visible
    TBool NetDone(TInt aId, TInt aErr, TInt aHttp, const TDesC8& aBody);   // ETrue: was ours
    CFbsBitmap* Picture(TSize& aSize) { aSize = iShown; return iShown.iWidth ? iBmp : NULL; }
    TBool Active() const { return iState == kt::PPlaying; }
    void ShowDue();                            // only the next picture, for the UI thread while it is busy with a long answer
    void Poll();                               // from the UI timer, about every 20 ms
private:
    CKPlayer(MKPlayerObserver& aObs, TBool a32);
    void ConstructL();
    TBool Begin(const yt::Str& aUa);
    void AskHead(TStream& aS);
    TBool OpenPicture(const yt::Str& aStsd);
    TBool OpenSound(const yt::Str& aStsd);
    void Go();
    // live channels
    void StartLive(TInt aKind);
    void FetchLive();
    void AskPiece(TStream& aS, const yt::Str& aUrl);
    void LiveDone(TStream& aS, TInt aErr, TInt aHttp, const TDesC8& aBody);
    void ListDone(TInt aErr, TInt aHttp, const TDesC8& aBody);
    void LiveFailed(TInt aHttp, const char* aWhy);
    TBool GotNumbered(TStream& aS, const TDesC8& aBody);
    TBool GotTs(const TDesC8& aBody);
    void AddLive(TStream& aS, TFrag* aF);
    TFrag* NewFrag(const TUint8* aData, TInt aLen);
    void AskNext(TStream& aS, TInt aAheadMs);
    void Fetch();
    TInt Ask(TStream& aS, TInt aFrom, TInt aTo, TInt aPrio);
    void GotHead(TStream& aS, const TDesC8& aBody);
    void GotFrag(TStream& aS, const TDesC8& aBody);
    TInt GotFrags(TStream& s, const TDesC8& aBody, TBool aCut);  void Keep(TStream& s, const TDesC8& aBody, TInt aFrom, TBool aHead);
    void Urge(TStream& s, TInt aLeft);
    TBool Lost(TInt aErr, TInt aHttp, TInt aBytes);
    TUint32 iGoneOn;
    TUint32 iLostAt;                 // since when the network is away, 0 = it is there
    void LearnRange(TBool aOk);
    void LearnServer(TStream& aS, TInt aErr, TInt aHttp);
    TInt StallSecs(TStream& aS) const { return aS.iStalls < 4 ? 4 : 0; }
    TInt LiveBehind() const { return iLive == 2 ? 20000 : 45000; }
    void Fail(TInt aErr, const char* aText);
    void ClearQ(TStream& aS);
    TInt BufferedEnd(TStream& aS);
    TFrag* Take(TStream& aS, TInt aGen);                 // decoder threads: next fragment, or NULL
    TBool Drop(TStream& aS, TFrag*& aF, TInt aGen);     // done with it; EFalse when a seek came in between
    TInt NewGen(TStream& aS, TFrag*& aF);               // after a seek: keeps aF when it holds the new place
    TBool AtEnd(TStream& aS) const { return iLive ? iLiveEnd : aS.iReady && aS.iNext >= (TInt)aS.iIndex.refs.size(); }
    TInt ClockMs();
    TInt StartThreads();
    void StopThreads();
    // sound thread
    static TInt SoundMain(TAny* aP);
    void SoundRunL();
    void FillSound(TInt aBuf);
    TInt DecodeSound(TInt16* aOut, TInt aMaxFrames, TInt& aMs);
    void MaoscOpenComplete(TInt aErr);
    void MaoscBufferCopied(TInt aErr, const TDesC8& aBuf);
    void MaoscPlayComplete(TInt aErr);
    static TInt SoundTick(TAny* aP);
    // picture thread
    static TInt PicMain(TAny* aP);
    void PicRun();

    MKPlayerObserver& iObs;
    CNet* iNet;
    TBool i32;
    RCriticalSection iLock;
    TBool iLockOk;
    TStream iV, iA;
    yt::Str iUa;
    E72Video* iVDec;
    E72Audio* iADec;
    RThread iSoundThr, iPicThr;
    TBool iThreads;
    volatile TInt iQuit, iGen, iSeekMs, iHold, iPaused, iEnded, iVol, iVolSet, iPicW, iPicH, iSoundErr;
    volatile TInt iState;                       // kt::PlState
    TInt iErr; yt::Str iErrText;
    TInt iDurMs, iW, iH;
    // live
    TInt iLive;                                 // 0: a film, 1: numbered pieces, 2: HLS list
    TBool iLiveEnd, iProbe;
    yt::VFormat iLvV, iLvA; yt::Str iHls, iHlsList; yt::HlsList iList;
    TInt iLvMaxH, iHead, iPieceMs, iListReq, iListTries, iPieces;
    TUint32 iHeadTick, iListTick, iPauseTick;
    volatile TInt iOnly, iRateMode, iHalf, iLost, iLostN; TUint32 iLostTick, iGoTick;
    TInt iByHeader, iClosed, iTrial; TBool iRanDry;            // how to ask for a part of a film: see LearnRange
    TInt iRetryAt;                              // NTickCount when a failed request may run again
    // sound thread's own
    CMdaAudioOutputStream* iOut;
    TMdaAudioDataSettings iSet;
    CPeriodic* iSTimer;
    enum { KBufs = 3, KFramesPerBuf = 4 };
    TUint8* iPcm[KBufs];
    TPtrC8 iPcmPtr[KBufs];
    TInt iPcmBusy[KBufs];
    TInt iRate, iSGen, iSmp, iOpenState;
    TFrag* iSFrag;
    struct TMark { TInt64 iAt; TInt iMs; TInt iLen; TInt iGen; };   // sound written: stream position (samples) -> film time
    enum { KMarks = 32 };
    TMark iMarks[KMarks]; TInt iMarkN;
    TInt64 iWritten, iCopied;
    volatile TInt iClockMs, iClockGen, iClockRun; volatile TUint32 iClockTick;
    // pictures
    enum { KPics = 12 };                        // a store of ready pictures: short busy moments do not show
    TPic iPics[KPics];
    CFbsBitmap* iBmp; TSize iShown, iBmpSize;
    volatile TInt iLate, iDropped, iDecoded, iLevel, iJumps, iDecIn, iDecMs, iBlitMs;
    TInt iShownN, iScrMs;
    TUint32 iStillTick; TInt iStillMax, iStillN, iStillGen;     // how long one picture stood on the screen
    volatile TInt iUnder;                                       // the sound device ran out of data
    TUint32 iLogTick;
};
#endif
