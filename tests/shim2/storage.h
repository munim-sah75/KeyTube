#pragma once
#define YT_STORAGE_SYM_H
#include "e32base.h"
inline const TDesC& StorageDataDir(){ static TBuf<64> b(_L("E:\\Data\\KeyTube\\")); return b; }
