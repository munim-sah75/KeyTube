#pragma once
#include "symnet.h"
inline void StoragePath(const TDesC& a,TDes& o){o.Zero();o.Append(_L("C:"));o.Append(a);} inline TBool StorageFindUserFile(RFs&,const TDesC&,TDes&){return EFalse;}
