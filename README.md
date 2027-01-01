# KeyTube

**A YouTube app for Nokia button phones.** Symbian S60 3rd Edition, native `.sis`, free.

KeyTube talks to YouTube directly. There is no server in between and no PC has to run.

> Beta: it works, but expect some problems. KeyTube is unofficial. It is not made or approved by YouTube or Google, and it can stop working when YouTube changes something.

> **AI disclaimer:** KeyTube's own code, this guide and the preview pictures were made with AI (Claude by Anthropic). The maker chose the features, tests the app on a real Nokia E72 and maintains it. The libraries under [Thanks and licences](#thanks-and-licences) are the work of their authors.

![KeyTube screens](docs/screens.png)

**[Download](../../releases)** | [Install](#install) | [Sign in](#sign-in) | [Keys](#keys) | [Problems](#problems-and-answers) | [For developers](docs/TECHNICAL.md)

## What it can do

- Play videos in 144p, 240p and 360p
- Play live videos and live channels
- Search, comments, Up next, autoplay, channels
- Full screen, sound only, jump forward and back
- Show Bangla titles correctly

With sign-in:

- Your own home feed and subscriptions
- History, Watch later, Liked videos and Playlists
- Like, dislike, subscribe, save to Watch later

## Phones

| Phone | Result |
|---|---|
| Nokia E72 | Works. Tested by the maker |
| Nokia N79 | Plays video (reported by a user) |
| Nokia N95 | Plays video (reported by a user) |
| Nokia E5 | The app opens (reported by a user) |
| E52, E55, E75, N85, C5-00 | Not tested, should work |
| E71, E63, E66, N82 | Not tested, may work |

Did you try another phone? Please [open an issue](../../issues) and write the model and the result.

## Install

1. Check the **date and time** of the phone. If they are wrong, nothing loads.
2. Open App. manager > Settings. Set **Software installation** to **All** and **Online certificate check** to **Off**.
3. Download `KeyTube-<version>.sis` from [Releases](../../releases) and copy it to the phone by cable, Bluetooth or memory card.
4. Open the file on the phone and install it.
5. Start KeyTube on Wi-Fi. To use mobile data, turn it on in Settings > Connection.

To update, install the new version over the old one.

## Sign in

You can use KeyTube without signing in. But on many networks YouTube refuses videos with "Sign in to confirm you're not a bot". Then sign in once.

Old phones cannot open Google's sign-in page, so KeyTube uses a cookie file that you make in a browser.

> **Warning: never send this file to anyone, and never attach it to an issue.** Whoever has it can use your Google account. A second Google account is safer than your main one.

### With a PC

1. In Chrome, install the extension **Get cookies.txt LOCALLY**. Check the name carefully. In its details, turn on **Allow in Incognito**.
2. Open an Incognito window and sign in to youtube.com.
3. With the YouTube page open, click the extension and export the cookies in **Netscape** format.
4. Close the window. **Do not press Sign out**, or the file stops working.
5. Copy the file to the phone as `E:\Data\KeyTube\cookie.txt`. Make the folders if they are missing.
6. In KeyTube, open **You > Sign in > I have copied it**.

### With an Android phone

1. Install Firefox and the add-on **cookies.txt** by Lennon Hill.
2. Sign in to youtube.com in Firefox.
3. With the YouTube page open, save the cookies file with the add-on.
4. Do not sign out, and do not open YouTube in Firefox again.
5. Send the file to the Nokia by Bluetooth and move it to `E:\Data\KeyTube\cookie.txt`.
6. In KeyTube, open **You > Sign in > I have copied it**. Then delete the file from the Android phone.

No memory card? The **Sign in** page in KeyTube shows the correct folder for your phone.

### Where does the cookie go?

It stays on your phone. KeyTube sends it only to youtube.com, over HTTPS, and checks the server's certificate. It is never written to the log. You can check this in `core/ytm.cpp`, `core/ytv.cpp` and `sym/net.cpp`.

## Keys

The number keys work without Fn. In the app: **You > Shortcut keys**.

| Key | In lists | While watching |
|---|---|---|
| OK | Open | Pause or play |
| Left, Right | | 10 seconds back or forward |
| Down | Next item | Details, comments, Up next |
| 1 | Home | 1 minute back |
| 2 | Subscriptions | Volume up |
| 3 | You | 1 minute forward |
| 4 | History | 10 seconds back |
| 5 | Watch later | Full screen, or fill the screen |
| 6 | Liked videos | 10 seconds forward |
| 7 | Page up | From the start |
| 8 | Live channels | Volume down |
| 9 | Page down | Next video |
| 0 | Refresh | Sound only |
| * | Video quality | Video quality |
| # | Search | Search |
| W | Save to Watch later | Save to Watch later |
| C | Go to channel | Comments |
| L, D | | Like, dislike |
| X | | Frame rate |
| K | All keys | All keys |

## Problems and answers

**It says YouTube wants a login.**
YouTube has refused your network. Try again later, try another network, or [sign in](#sign-in) once.

**Nothing loads.**
Check the date and time of the phone, then the Wi-Fi.

**The video keeps stopping to load.**
Set Settings > Video quality to 144p. If that does not help, try turning off Wi-Fi power saving: phone Settings > Connection > Wireless LAN > Options > Advanced settings. Set Automatic configuration to Disabled, then Power saving to Disabled. The battery drains faster.

**The picture is not smooth.**
Set Settings > Frame rate to Half.

**The phone will not install it.**
Check step 2 of [Install](#install).

**My feed stopped working after some time.**
The cookie is too old. Make a new one with the same steps.

**Something else?**
[Open an issue](../../issues) with the phone model, the KeyTube version, the time it happened, and `keytube_log.txt`. The log is on the memory card (`E:\keytube_log.txt`), or in `C:\data` when there is no card. It does not contain your sign-in.

## For developers

KeyTube is C++ for the S60 3rd Edition FP2 SDK. Folders, build steps and notes on how the parts work are in [docs/TECHNICAL.md](docs/TECHNICAL.md). Pull requests are welcome.

## Thanks and licences

KeyTube is under the [MIT licence](LICENSE). It is built on the work of others:

- [RetroTube](https://github.com/RetroSym/RetroTube), [RetroYTM](https://github.com/manojanasuri16/RetroYTM) and [RetroTLS](https://github.com/RetroSym/retrotls-s60) by Manoj Anasuri (MIT)
- [FFmpeg](https://ffmpeg.org) 4.4.5, used unchanged (LGPL 2.1 or later). Its source is next to the app in Releases
- BearSSL by Thomas Pornin (MIT), QuickJS-ng (MIT), HarfBuzz (MIT), stb (public domain)
- Noto Sans Bengali by Google (OFL 1.1)

The full texts are in [`third_party/`](third_party).
