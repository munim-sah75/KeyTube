// storage: the app's data folder on the first usable drive of E:, F:, C: (core/storage.h decides).
//   "E:\Data\KeyTube\" on the 808 (mass memory), "F:\Data\KeyTube\" on a 603 (no E:, card F:),
//   "C:\Data\KeyTube\" only when there is no card (the caches are kept small there).
// Picked once per run, on first use. Safe to read from any thread after that.
#ifndef YT_STORAGE_SYM_H
#define YT_STORAGE_SYM_H
#include <e32base.h>
#include <f32file.h>

void StorageInit(RFs& aFs);            // optional: picks now (else on the first call below)
TChar StorageDrive();                  // 'E', 'F' or 'C'
const TDesC& StorageDataDir();         // "<drive>:\\Data\\KeyTube\\"
// <drive>: + aNoDrive, e.g. StoragePath(_L("\\Data\\KeyTube\\iap.txt"), p)
void StoragePath(const TDesC& aNoDrive, TDes& aOut);
// a file the user copies to the phone (cookie.txt, an access point override): the first that
// exists on E:, F:, C:. EFalse (aOut = the data drive's path) when none.
TBool StorageFindUserFile(RFs& aFs, const TDesC& aNoDrive, TDes& aOut);
#endif
