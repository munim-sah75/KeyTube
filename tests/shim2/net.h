#pragma once
#define YT_NET_H
#include "e32base.h"
enum { KNetPrioUser };
struct CNet { TInt GetToFile(const TDesC8& u,const TDesC8& h,const TDesC& p,TBool a,TInt pr,TInt r=0); void Cancel(TInt id); };
