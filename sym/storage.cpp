// storage: see storage.h
#include "storage.h"
#include "drivepick.h"
#include "log.h"

static TBuf<2> gDrive;
static TBuf<24> gDataDir;

static void State(RFs& aFs, TChar aLetter, yt::DriveState& aOut)
    {
    aOut.letter = (char)(TUint)aLetter;
    aOut.present = false;
    aOut.writable = false;
    aOut.freeBytes = -1;
    TInt drv;
    if (RFs::CharToDrive(aLetter, drv) != KErrNone) return;
    TDriveInfo di;
    if (aFs.Drive(di, drv) != KErrNone) return;
    if (di.iType == EMediaNotPresent || di.iType == EMediaUnknown || di.iType == EMediaRom) return;
    if (di.iDriveAtt & (KDriveAttRom | KDriveAttRemote | KDriveAttSubsted)) return;
    aOut.present = true;
    aOut.writable = (di.iMediaAtt & (KMediaAttWriteProtected | KMediaAttLocked)) == 0;
    TVolumeInfo vi;
    if (aFs.Volume(vi, drv) == KErrNone) aOut.freeBytes = vi.iFree;
    else aOut.present = false;        // e.g. a card that is not formatted / is being used over USB
    }

void StorageInit(RFs& aFs)
    {
    if (gDataDir.Length()) return;
    yt::DriveState d[3];
    State(aFs, 'E', d[0]);
    State(aFs, 'F', d[1]);
    State(aFs, 'C', d[2]);
    char c = yt::PickDataDrive(d, 3);
    gDrive.Zero();
    gDrive.Append(TChar(c));
    gDataDir.Copy(gDrive);
    gDataDir.Append(_L(":\\Data\\KeyTube\\"));
    LogF("storage: E %d/%d F %d/%d -> %c:", d[0].present ? 1 : 0, d[0].writable ? 1 : 0,
         d[1].present ? 1 : 0, d[1].writable ? 1 : 0, (TInt)c);
    }

static void EnsureInit()
    {
    if (gDataDir.Length()) return;
    RFs fs;
    if (fs.Connect() != KErrNone) { gDrive.Copy(_L("C")); gDataDir.Copy(_L("C:\\Data\\KeyTube\\")); return; }
    StorageInit(fs);
    fs.Close();
    }

TChar StorageDrive() { EnsureInit(); return gDrive[0]; }
const TDesC& StorageDataDir() { EnsureInit(); return gDataDir; }

void StoragePath(const TDesC& aNoDrive, TDes& aOut)
    {
    EnsureInit();
    aOut.Copy(gDrive);
    aOut.Append(':');
    aOut.Append(aNoDrive.Left(aOut.MaxLength() - 2));
    }

TBool StorageFindUserFile(RFs& aFs, const TDesC& aNoDrive, TDes& aOut)
    {
    static const TText KOrder[] = { 'E', 'F', 'C' };
    TEntry e;
    for (TInt i = 0; i < 3; i++)
        {
        aOut.Zero();
        aOut.Append(TChar(KOrder[i]));
        aOut.Append(':');
        aOut.Append(aNoDrive.Left(aOut.MaxLength() - 2));
        if (aFs.Entry(aOut, e) == KErrNone) return ETrue;
        }
    StoragePath(aNoDrive, aOut);
    return EFalse;
    }
