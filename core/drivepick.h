// drivepick: where the app keeps its data (settings, sound cache, thumbnails). Portable, no Symbian.
// Order: E: (mass memory / card), then F: (the card on phones without mass memory, e.g. the 603),
// then C: (phone memory) only when neither can be written. On C: the caches are kept small
// (cache.h KMaxCacheOnC, thumbs.cpp KThumbFilesOnC).
#ifndef YT_DRIVEPICK_H
#define YT_DRIVEPICK_H

namespace yt {

struct DriveState
{
    char letter;              // 'C', 'E', 'F'
    bool present;             // media in the drive
    bool writable;            // not ROM, not write protected
    long long freeBytes;      // free space, -1 = unknown
};

const long long KMinFreeBytes = 2 * 1024 * 1024;   // a drive with less is skipped (E:, F:)

// The first usable of E:, F:, C: among aDrives (any order, missing letters = not present).
// Returns 'C' when nothing else can be used, even if C: is nearly full.
char PickDataDrive(const DriveState* aDrives, int aCount);

}
#endif
