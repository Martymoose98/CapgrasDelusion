"""replicant_movie.py - unwrap NieR Replicant ver.1.22474487139's movies (data/movie/*.arc) to playable .wmv files.

    python replicant_movie.py <MOVIE_*.arc | movie folder> [out folder]

A movie .arc is NOT a zstd archive: it is a 24-byte "MARC" header around one ASF (Windows Media) file, which the game
plays through Media Foundation (the exe imports MFReadWrite.dll; tp::movie::MovieReaderWin, CMFByteStream).

    0x00  char[4] "MARC"
    0x04  u32     version (1)
    0x08  u32     header size (0x18)
    0x0C  u32     0
    0x10  u64     payload size (the file size - 0x18)
    0x18  ...     the ASF file (starts with the ASF header GUID 75B22630-668E-11CF-A6D9-00AA0062CE6C)
No third-party module needed.
"""
import os
import struct
import sys

ASF_HEADER_GUID = bytes.fromhex('3026b2758e66cf11a6d900aa0062ce6c')


def unwrap(path, out_dir):
    with open(path, 'rb') as f:
        head = f.read(0x18)
        magic, version, header_size, _, payload = struct.unpack('<4sIIIQ', head)
        if magic != b'MARC':
            print('%s: not a MARC movie (%r)' % (path, magic))
            return False
        f.seek(header_size)
        first = f.read(16)
        kind = 'wmv' if first == ASF_HEADER_GUID else 'bin'
        out = os.path.join(out_dir, os.path.splitext(os.path.basename(path))[0] + '.' + kind)
        f.seek(header_size)
        with open(out, 'wb') as o:
            left = payload
            while left > 0:
                chunk = f.read(min(left, 16 << 20))
                if not chunk:
                    break
                o.write(chunk)
                left -= len(chunk)
    print('%s -> %s (MARC v%d, %d bytes%s)' % (os.path.basename(path), out, version, payload,
                                              '' if kind == 'wmv' else ', payload is not ASF'))
    return True


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 1
    src = argv[1]
    out_dir = argv[2] if len(argv) > 2 else (src if os.path.isdir(src) else os.path.dirname(os.path.abspath(src)))
    os.makedirs(out_dir, exist_ok=True)
    paths = [os.path.join(src, n) for n in sorted(os.listdir(src)) if n.lower().endswith('.arc')] if os.path.isdir(src) \
        else [src]
    ok = all([unwrap(p, out_dir) for p in paths])
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv))
