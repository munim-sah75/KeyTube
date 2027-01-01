// auth.h: sign-in cookie handling (port of pys60/auth.py). The cookie is read from
// \Data\KeyTube\cookie.txt on E:, F: or C: (the first found; see storage.h), a Netscape
// cookies.txt export or the browser's Cookie header.
// SAPISIDHASH signing itself is done by the core builders (yt::Session.cookie).
// The cookie is never logged.
#ifndef YT_AUTH_H
#define YT_AUTH_H
#include <e32base.h>
#include <f32file.h>
#include "ytstr.h"

_LIT(KCookieDir, "\\Data\\KeyTube\\");
_LIT(KCookieNoDrive, "\\Data\\KeyTube\\cookie.txt");   // on E:, F: or C: (StorageFindUserFile)

namespace auth {
// text of cookie.txt -> "name=value; ..." for youtube.com; "" when there is no SAPISID.
yt::Str ParseCookie(const yt::Str& aText);
// reads + parses the file; "" when missing/unusable
yt::Str ReadCookieFile(RFs& aFs, const TDesC& aPath);
}
#endif
