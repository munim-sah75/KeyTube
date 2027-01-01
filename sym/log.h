// Tiny shared logger: keytube_log.txt in the root of E:, else F: (a phone without mass
// memory), else C:\data\ (header only, thread-safe: each call opens its own RFs/RFile and
// appends one line; the drive is looked up once).
//   LogLine("text");  LogF("net %d ms", ms);  (Symbian format: %d %u %x %s(char*) %S(TDesC8*))
#ifndef YT_LOG_H
#define YT_LOG_H
#include <e32std.h>
#include <e32base.h>
#include <f32file.h>

// E:\keytube_log.txt, F:\keytube_log.txt or C:\data\keytube_log.txt (the first drive with
// writable media; same order as storage.h). ui_log.cpp writes the same file.
static inline const TDesC& YtLogPath(RFs& aFs)
{
    static TBuf<32> path;
    if (path.Length()) return path;
    TBuf<32> p(_L("C:\\data\\keytube_log.txt"));
    TInt drv;
    TDriveInfo di;
    static const TText order[2] = { 'E', 'F' };
    for (TInt i = 0; i < 2; i++) {
        if (RFs::CharToDrive(TChar(order[i]), drv) != KErrNone) continue;
        if (aFs.Drive(di, drv) != KErrNone) continue;
        if (di.iType == EMediaNotPresent || di.iType == EMediaUnknown || di.iType == EMediaRom) continue;
        if (di.iMediaAtt & (KMediaAttWriteProtected | KMediaAttLocked)) continue;
        p.Zero();
        p.Append(TChar(order[i]));
        p.Append(_L(":\\keytube_log.txt"));
        break;
    }
    path.Copy(p);              // two threads may both get here: they write the same text
    return path;
}

static inline void LogLine(const char* aText)
{
    TBuf8<512> line;
    TTime now;
    now.HomeTime();
    TDateTime dt = now.DateTime();
    line.Format(_L8("%02d:%02d:%02d.%03d "), dt.Hour(), dt.Minute(), dt.Second(),
        dt.MicroSecond() / 1000);
    TPtrC8 t((const TUint8*)aText);
    line.Append(t.Left(line.MaxLength() - line.Length() - 2));
    line.Append(_L8("\r\n"));
    RFs fs;
    if (fs.Connect() != KErrNone) return;
    RFile f;
    TInt err = KErrInUse;
    for (TInt i = 0; i < 5 && err == KErrInUse; i++) {
        err = f.Open(fs, YtLogPath(fs), EFileWrite | EFileShareAny);
        if (err == KErrNotFound) err = f.Create(fs, YtLogPath(fs), EFileWrite | EFileShareAny);
        if (err == KErrInUse) User::After(2000);
    }
    if (err == KErrNone) {
        TInt pos = 0;
        f.Seek(ESeekEnd, pos);
        f.Write(line);
        f.Close();
    }
    fs.Close();
}

// Over 384 KB: only the newest 192 KB stay. Called by the UI thread at the start and every few minutes.
static inline void LogTrim()
{
    const TInt KMax = 384 * 1024, KKeep = 192 * 1024;
    RFs fs;
    if (fs.Connect() != KErrNone) return;
    TEntry e;
    if (fs.Entry(YtLogPath(fs), e) == KErrNone && e.iSize > KMax) {
        HBufC8* h = HBufC8::New(KKeep);
        RFile f;
        TBuf<40> tmp(YtLogPath(fs));
        tmp.Append(_L("p"));
        if (h && f.Open(fs, YtLogPath(fs), EFileRead | EFileShareAny) == KErrNone) {
            TPtr8 p = h->Des();
            TInt err = f.Read(e.iSize - KKeep, p);
            f.Close();
            TInt cut = p.Locate('\n') + 1;                   // begin with a whole line
            if (err == KErrNone && f.Replace(fs, tmp, EFileWrite) == KErrNone) {
                err = f.Write(_L8("(older lines were removed)\r\n"));
                if (err == KErrNone) err = f.Write(p.Mid(cut));
                f.Close();
                if (err != KErrNone || fs.Replace(tmp, YtLogPath(fs)) != KErrNone) fs.Delete(tmp);   // in use: next time
            }
        }
        delete h;
    }
    fs.Close();
}

class TLogOverflow8 : public TDes8Overflow
{
public:
    void Overflow(TDes8&) {}      // too long: cut instead of panicking
};

static inline void LogF(const char* aFmt, ...)
{
    TBuf8<400> b;
    TPtrC8 fmt((const TUint8*)aFmt);
    VA_LIST list;
    VA_START(list, aFmt);
    TLogOverflow8 ov;
    b.AppendFormatList(fmt, list, &ov);
    VA_END(list);
    if (b.Length() > b.MaxLength() - 1) b.SetLength(b.MaxLength() - 1);
    b.Append(TChar(0));
    LogLine((const char*)b.Ptr());
}
#endif
