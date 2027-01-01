#!/usr/bin/env python3
"""Turns a modern ARM EABI5 relocatable object into one the 2005 Symbian linker accepts:
EABI version 4 flags, and R_ARM_CALL / R_ARM_JUMP24 back to the older R_ARM_PC24."""
import struct, sys
b = bytearray(open(sys.argv[1], 'rb').read())
shoff, = struct.unpack_from('<I', b, 32)
struct.pack_into('<I', b, 36, 0x04000000)
esz, n = struct.unpack_from('<HH', b, 46)
cnt = 0
for i in range(n):
    s = shoff + i * esz
    typ, _, _, off, size = struct.unpack_from('<IIIII', b, s + 4)
    if typ != 9: continue                       # SHT_REL
    for o in range(off, off + size, 8):
        info, = struct.unpack_from('<I', b, o + 4)
        t = info & 255
        if t in (28, 29): t = 1; cnt += 1
        elif t == 40: t = 0
        elif t not in (1, 2, 3, 0): sys.exit('relocation type %d not handled' % t)
        struct.pack_into('<I', b, o + 4, (info & ~255) | t)
open(sys.argv[2], 'wb').write(b)
print(sys.argv[2], len(b), 'bytes,', cnt, 'call relocations changed')
