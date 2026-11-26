"""Unpacks the graphics files of Blade Warrior (.POL, .B, .M).
A file is a series of blocks: a 16-bit size, then a compressed stream that
gives that many bytes; size 0 ends the file. Codes (top 2 bits; count in the
low 6 bits, 0 = 64): 00 literal bytes follow, 40 zeros, 80 0xFF bytes,
C0 copy from 'next byte' bytes back."""
import sys, struct

def unpack(data):
    blocks = []; p = 0
    while p + 2 <= len(data):
        size = struct.unpack_from('<H', data, p)[0]; p += 2
        if size == 0: break
        out = bytearray()
        while len(out) < size and p < len(data):
            b = data[p]; p += 1
            n = b & 0x3F or 64
            t = b & 0xC0
            if t == 0x00: out += data[p:p + n]; p += n
            elif t == 0x40: out += bytes(n)
            elif t == 0x80: out += b'\xff' * n
            else:
                d = data[p]; p += 1
                for i in range(n): out.append(out[len(out) - d])
        blocks.append(bytes(out[:size]))
    return blocks, p

if __name__ == '__main__':
    for fn in sys.argv[1:]:
        data = open(fn, 'rb').read()
        blocks, used = unpack(data)
        print('%-18s %6d bytes, %3d blocks, used %d: sizes %s' % (fn, len(data), len(blocks), used,
              [len(b) for b in blocks[:8]]), ' first:', blocks[0][:12].hex(' ') if blocks else '')
