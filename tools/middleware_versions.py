"""middleware_versions.py - print the version evidence an MSVC x64 image carries, for comparing two games' middleware.

    python middleware_versions.py <image.exe> [more images or DLLs ...]

For each file: the PE linker version and timestamp, the Rich header's compiler/linker build records (product id,
build, count), the VS_FIXEDFILEINFO file version when there is a version resource, and every printable string that
matches a list of middleware version patterns (Wwise, Enlighten, zstd, Lua, mruby, CRI, TBB, ImGui, Steam interface
versions, D3DCompiler, XInput, Media Foundation, zlib, libpng, ...). Nothing is interpreted beyond printing; the
reading is done in the notes that cite this tool.

Written 2026-12-21 for docs/startup_and_entities.md. No third-party modules.
"""
import datetime
import re
import struct
import sys

RICH_KEY_OFFSET = 4
MIN_STRING_LENGTH = 4
PATTERNS = [
    rb'Wwise[ -]v?\d[\w .()-]{0,40}', rb'AK::SoundEngine', rb'Audiokinetic[\w ,.()-]{0,60}', rb'AkVersion[\w]{0,20}',
    rb'Enlighten[ _]?\d[\w .]{0,20}', rb'enlighten[\\/][\w.-]{0,40}', rb'Geomerics[\w .,()-]{0,60}',
    rb'zstd[ _v]?\d\.\d+\.\d+', rb'ZSTD[_ ]?v?\d[\w.]{0,10}', rb'\$Lua: [^$]{0,80}\$', rb'Lua \d\.\d[\w .]{0,10}',
    rb'mruby \d[\w .()-]{0,40}', rb'MRUBY_VERSION', rb'CRI [\w]{0,20} Ver[\w .]{0,40}', rb'CRI[\w]{0,20}/PC[\w .]{0,40}',
    rb'TBB: [\w .]{0,60}', rb'TBB_INTERFACE_VERSION[\w ]{0,10}', rb'tbb[\w]{0,10}\.dll', rb'Dear ImGui[\w .]{0,20}',
    rb'imgui[\w .]{0,6}\d\.\d+[\w]*', rb'Steam\w{2,30}0\d\d', rb'STEAM\w{2,30}_VERSION\d{3}', rb'D3DCOMPILER_\d+\.dll',
    rb'd3dcompiler_\d+\.dll', rb'XINPUT\d_\d\.dll', rb'xinput\d_\d\.dll', rb'XInput\d_\d\.dll', rb'MFPlat\.dll', rb'mfplat\.dll',
    rb'MFReadWrite\.dll', rb'deflate \d\.\d[\w .-]{0,40}', rb'inflate \d\.\d[\w .-]{0,40}', rb'libpng version[\w .-]{0,30}',
    rb'Havok[\w .-]{0,30}', rb'PhysX[\w .-]{0,20}', rb'FMOD[\w .-]{0,20}', rb'Bink[\w .-]{0,20}', rb'Scaleform[\w .-]{0,20}',
    rb'Microsoft \(R\) [\w ]{0,40}', rb'jenkins[\w./-]{0,60}', rb'build_\w{0,40}\d+',
]


def pe_info(data):
    pe = struct.unpack_from('<I', data, 0x3C)[0]
    timestamp = struct.unpack_from('<I', data, pe + 8)[0]
    optional = pe + 24
    major, minor = data[optional + 2], data[optional + 3]
    return pe, timestamp, major, minor


def rich_records(data, pe):
    end = data.find(b'Rich', 0x80, pe)
    if end < 0:
        return []
    key = struct.unpack_from('<I', data, end + RICH_KEY_OFFSET)[0]
    start = data.rfind(struct.pack('<I', 0x536E6144 ^ key), 0x80, end)   # 'DanS' xor key
    records = []

    for offset in range(start + 16, end, 8):
        comp_id = struct.unpack_from('<I', data, offset)[0] ^ key
        count = struct.unpack_from('<I', data, offset + 4)[0] ^ key
        records.append((comp_id >> 16, comp_id & 0xFFFF, count))

    return records


def file_version(data):
    marker = 'VS_VERSION_INFO'.encode('utf-16-le')
    at = data.find(marker)
    if at < 0:
        return None
    fixed = data.find(struct.pack('<I', 0xFEEF04BD), at)
    if fixed < 0:
        return None
    ms, ls = struct.unpack_from('<II', data, fixed + 8)
    return '%d.%d.%d.%d' % (ms >> 16, ms & 0xFFFF, ls >> 16, ls & 0xFFFF)


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 1

    for path in argv[1:]:
        data = open(path, 'rb').read()
        pe, timestamp, major, minor = pe_info(data)
        print('=== %s' % path)
        print('size %d, linker %d.%d, timestamp %s UTC' % (len(data), major, minor,
                                                         datetime.datetime.utcfromtimestamp(timestamp)))
        print('file version:', file_version(data))
        records = rich_records(data, pe)
        builds = sorted({build for prod, build, count in records if build})
        print('rich header: %d records, tool builds %s' % (len(records), builds))
        found = {}

        for pattern in PATTERNS:
            for match in re.finditer(pattern, data):
                text = match.group(0).decode('latin-1').strip()
                found.setdefault(text, 0)
                found[text] += 1

        for text in sorted(found):
            print('  %4d  %s' % (found[text], text))

    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
