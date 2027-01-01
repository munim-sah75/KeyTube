# KeyTube for developers

Back to the [README](../README.md).

## Folders
| Folder | What |
|---|---|
| `ui/` | All screens and keys. Portable C++, also runs in the PC preview |
| `core/` | YouTube requests and readers, MP4 reader (from RetroTube, with additions at the end of `ytv.cpp`) |
| `sym/` | Symbian parts: app, player, network |
| `codec/` | FFmpeg (H.264, AAC) wrapper and its build for the phone |
| `helper/` | Optional helper for the PC (Python, yt-dlp) |
| `rtls/` | RetroTLS core; KeyTube's copy also allows plain connections to home network addresses |
| `tests/` | Reader test, PC preview, real-time player test, test of the decoder inside the finished program |

## Build (Linux)
1. RetroSym/symbian-s60v3-toolchain with the S60 3rd FP2 SDK (Nokia licence, not included here). Rename the SDK's
   `epoc32/tools/perl` folder, it hides the real perl.
2. FFmpeg n4.4.5: configure with `codec/ffmpeg_configure.sh` (needs arm-none-eabi-gcc), then `make`.
3. `build_tls.sh` (RetroSym/retrotls-s60), then `build.sh`. The paths are variables at the top of each script.
4. `cert/` holds the signing key. It is not in the public source; `pack.sh` makes a new one when it is missing.
   The maintainer must keep his: without it later versions cannot be installed over older ones.

## Playing with the user's own login (since 0.4.0)
YouTube often refuses films without a login ("confirm you're not a bot"). When cookie.txt is there, KeyTube asks as the
TV web client with the user's login (`VLoginPlayerRequest`). Its links carry an `n` value that must be changed by
YouTube's own player script, else the video servers answer 403. `sym/unlock` does this on the phone:
1. `core/nfind` finds the function in the script (same method as yt-dlp/ejs, but on the text, in 48 KB pieces).
2. `js/` is QuickJS (quickjs-ng, commit 2605c2a, MIT) with its own small memory manager, in its own thread and heap.
3. The compiled form is kept in `Data\KeyTube\player\<id>.bin` until YouTube changes the player.
Checked with real scripts 3661b2b3 and a8a2a618 (variant tcl): same answers as yt-dlp, about 15 MB of memory.
When it stops working after a YouTube change: compare `core/nfind.cpp` with yt-dlp/ejs `src/yt/solver/nsig.ts`.
Every thread: at most 80 KB (0x14000) of stack, Symbian refuses more with KErrTooBig (-40).
Tests: `tests/solve_test.cpp`, `tests/unlock_test.sh`, `tests/make_player.py`, `tests/ref.mjs` (yt-dlp's answer).

## Since 0.5.0
- **Bangla**: `bn/` (HarfBuzz for the joined letters, stb_truetype for the pictures of the letters, a cut-down Noto Sans Bengali).
  Only Bangla words go there; the phone's own font draws the rest. `tests/bn_test.cpp`.
- **Live channels**: `core/live.*` (HLS lists, MPEG-TS, piece numbers) and the live part of `sym/kplayer.cpp`. First way: the
  numbered pieces of the separate streams (`&sq=N`, newest number from the header `X-Head-Seqnum`), second way: the HLS list.
  `tests/live_test.sh <folder>`; the folder holds 40 pieces of 2 s made with ffmpeg: `t000.ts`..., `vinit.mp4`, `v000.m4s`..., `ainit.mp4`, `a000.m4s`...
- **Frame rate**: automatic / full / half. Half shows every second picture, always evenly, and skips decoding of hidden pictures that
  no other picture needs. Automatic goes to half when 5 or more pictures are lost in 6 s. `tests/rate_test.sh`.
- **Locked links** (`signatureCipher`): solved together with n by the same player script (`"s:" + signature`).
- **Keys**: `Ui::Hotkey`, list for the user in `Ui::BuildKeys`.

## Since 0.5.1
- Film is fetched in larger parts (8 to 30 s in one request), because each request can cost a new TLS connection (0.7 to 1.8 s on the E72).
  `CKPlayer::AskNext`, `LearnRange`; `tests/net_test.cpp` compares starts and stops on such a network.
- YouTube's pages are asked for packed (gzip, unpacked by the phone's ezlib in `net.cpp`); the details page waits until film is stored.
- The log's `net:` lines say how long the handshake took and whether the connection stays open.
- Full view: the time bar shows for 4 s after any key (`Ui::WakeBar`), `Ui::FilmBottom` keeps the film from drawing over it.

## Since 0.5.2
- A film address that is redirected to another server is remembered (`CKPlayer::LearnServer`): before, each piece needed two new connections.
- A film request on which no byte moves for 4 s is given up (`KNetErrStalled`), its complete pieces are used and the rest is asked again on a
  new connection; after 4 such stops in a row the usual long wait applies. Server addresses are kept for 10 minutes.
- Live channels begin 30 s behind the newest piece (HLS 20 s). Film is stored up to 75 s ahead.
- YouTube's player script is fetched packed (3.4 MB -> 1.1 MB). Quick jumps: only the last one is fetched.

## Since 0.5.3
- 0.5.2 could not load anything: `CWorker` was cleared with zeros after its constructors ran, and a `TInetAddr` (a descriptor) in it then had
  room for 0 bytes; storing the first address ended the network thread (USER 11). Addresses are kept as numbers, and the memory is cleared
  before the constructors run.
- `CNetWatch` sees when the network thread ends by itself: the reason goes to the log, its request gets an error, the others go on with a new thread.
- **Before every release** run `tests/real_net_test.sh` and `CRASH=1 tests/real_net_test.sh`: the real `sym/net.cpp` and TLS code against a local
  HTTPS server, under strict Symbian rules (`tests/shim3`). The other tests use a stand-in for the network and cannot find such faults.

## Since 0.6.0
- **Connection**: only Wi-Fi is used unless Settings > Connection allows mobile data (`CNet::SetMobile`). An access point is remembered (`iap.txt`)
  only after a server answered on it; one that failed goes to the end of the list for a minute, and the next one is tried at once.
  `IAPS=1 tests/real_net_test.sh`.
- The log keeps at most 384 KB (`LogTrim`, `tests/log_test.sh`).
- About > Licences shows the full texts: `ui/licences.h`, made by `tools_licences.py` from `third_party/`.
- The sign-in page says whether the file is missing or has no sign-in in it. "Video helper" is only in Settings when an address was set before.

## Since 0.6.1
- The film goes on while a long answer is read: the readers call `yt::Breathe`, the app shows the next picture there (`CKPlayer::ShowDue`).
  Before, each video stood still for about 0.4 s when its "Up next" list came. `tests/breath_test.cpp`, `tests/player_test.sh`.
- The log says how long the longest still picture was, how often one stood over 250 ms, and how often the sound device ran empty.
  **Goal for a release: 0 over 250 ms and no "buffering" lines in 10 minutes on a normal Wi-Fi.**

## Since 0.6.2
Playback only, no new features.
- A download that breaks off is continued where it stopped. Before, a sound piece that was two thirds here was fetched again from the first byte.
- The begin of the next piece that comes with the first request is kept too (up to 80 KB less at each start).
- Wi-Fi lost in the middle of a film or a live channel: the stored part plays on, the app starts the connection again in the background, and gives up only after 2 minutes with nothing left to play (before: about 10 seconds, also with film left).
- A connection that the phone still shows but that is dead (3 requests in a row without one byte) is closed and started anew.

## Since 0.6.3
Playback only, no new features.
- Live channels begin 45 s behind the newest piece (before: 30 s), so that a longer hole in the Wi-Fi does not show. Channels that come as an HLS list stay at 20 s.
- A piece that was asked for while there was plenty becomes urgent when the store sinks, without losing its place. Before, the sound could be overtaken by pictures and run out.
- Films: a big download that would come too late is ended early, what has arrived is kept, and a smaller part is asked for. Before, it was thrown away.
- Log: the half second after a pause no longer counts as a still picture.
