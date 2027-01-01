#include "drivepick.h"

namespace yt {

static char Up(char c) { return (c >= 'a' && c <= 'z') ? (char)(c - 'a' + 'A') : c; }

static bool Usable(const DriveState* aDrives, int aCount, char aLetter, bool aNeedFree)
{
    for (int i = 0; i < aCount; i++) {
        const DriveState& d = aDrives[i];
        if (Up(d.letter) != aLetter) continue;
        if (!d.present || !d.writable) return false;
        if (aNeedFree && d.freeBytes >= 0 && d.freeBytes < KMinFreeBytes) return false;
        return true;
    }
    return false;
}

char PickDataDrive(const DriveState* aDrives, int aCount)
{
    if (Usable(aDrives, aCount, 'E', true)) return 'E';
    if (Usable(aDrives, aCount, 'F', true)) return 'F';
    return 'C';
}

}
