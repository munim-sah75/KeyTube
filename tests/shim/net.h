#pragma once
#define YT_NET_H
#include "shim.h"
#include <string>
enum { KNetErrStalled=-1002, KNetErrIo=-8, KNetErrTimeout=-12, KNetErrShort=-13, KNetErrCut=-1003, KNetErrDns=-2, KNetErrConnect=-3, KNetErrTls=-4, KNetErrNone=-14 };
enum { KNetPrioPlayback=1, KNetPrioPrefetch=2 };
struct CNet { int nRe; void SetPrio(int id, int p); bool Cut(int id); bool Offline() const { return false; } void RetryNow() {} void Reconnect() { nRe++; } TInt Get(const TDesC8& u,const TDesC8&,TInt,TInt=0); std::string iMovedTo; TPtrC8 LastUrl() const { return TPtrC8((const TUint8*)iMovedTo.data(), iMovedTo.size()); } void Cancel(TInt id); int iHead, iKeep; TInt LastKeep() const { return iKeep; } TInt LastHeadSeq() const { return iHead; } CNet() : iHead(-1), iKeep(0) {} };
