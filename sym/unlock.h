// unlock: solves the puzzles in signed-in film links on the phone itself.
// First time (and when YouTube changes its player, every few days or weeks): downloads the player
// script, takes it apart in small pieces (core/nfind) and keeps the compiled form in
// <data folder>\player\<id>.bin. Later that file is enough. Runs in its own thread with its own
// memory, which is given back completely each time.
#ifndef KT_UNLOCK_H
#define KT_UNLOCK_H
#include <e32base.h>
#include <f32file.h>
#include "ytstr.h"
class CNet;

class CUnlock : public CBase
{
public:
    CUnlock(CNet* aNet) : iNet(aNet) {}
    ~CUnlock();
    enum { KMax = 4 };
    // aIn: up to 4 puzzles, a link's n value or "s:" + the signature of a locked link
    void Start(const yt::Str& aPlayer, const yt::Vec<yt::Str>& aIn);
    void Cancel() { iWanted = EFalse; }           // the preparation goes on, it is useful for the next film
    // 0 = busy (aText: what it does), 1 = done, -1 = failed (aText: why)
    TInt State(yt::Vec<yt::Str>& aOut, yt::Str& aText);
    TBool NetDone(TInt aId, TInt aErr, TInt aHttp);
private:
    static TInt Main(TAny* a);
    TInt Work();
    TInt FromSaved(RFs& aFs, const TDesC& aName);
    TInt FromScript(RFs& aFs, const TDesC& aName, const TDesC& aSaved);
    TInt Solve(struct KtJs* k);
    void Next();
    void Launch();
    void Path(TDes& aOut, const char* aExt);
    CNet* iNet;
    TBool Same() const; void TakeIn(); void Give(yt::Vec<yt::Str>& aOut) const;
    yt::Str iId, iWantId; yt::Vec<yt::Str> iW;
    TBool iWanted, iRunning, iTriedNew;
    TInt iReq, iState, iStack, iHeapMax;
    RThread iThr; TRequestStatus iSt;
    yt::Str iText;
    // for the thread
    TBuf<128> iJs, iBin;
    enum { KLen = 400 };
    TBuf8<KLen> iIn[KMax], iOut[KMax]; TInt iCount;
    TBuf8<360> iInfo;
    volatile TInt iPhase, iDone, iMem;
    TUint32 iT0;
};
#endif
