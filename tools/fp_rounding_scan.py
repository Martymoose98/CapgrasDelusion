"""fp_rounding_scan.py - count the x64 instructions whose result depends on the SSE / x87 rounding mode.

    python fp_rounding_scan.py <image.exe>

Walks every function range in the image's exception directory (.pdata) with capstone and counts the conversions that
follow the current rounding mode (cvtss2si, cvtsd2si, cvtps2dq, cvtpd2dq, fistp, roundss/sd/ps with the "use MXCSR"
bit) against the truncating ones (cvttss2si, cvttsd2si, cvttps2dq), plus every ldmxcsr / stmxcsr / fldcw. Prints the
counts and, for the rounding-dependent ones, the start of each function that holds one.

Written 2026-12-21 for docs/startup_and_entities.md. Needs the capstone module (pip install capstone).
"""
import collections
import struct
import sys

import capstone

EXCEPTION_DIRECTORY = 3
DATA_DIRECTORY_OFFSET = 112
RUNTIME_FUNCTION_SIZE = 12
ROUND_USES_MXCSR = 4
MODE_DEPENDENT = ('cvtss2si', 'cvtsd2si', 'cvtps2dq', 'cvtpd2dq', 'fistp', 'fist', 'frndint')
TRUNCATING = ('cvttss2si', 'cvttsd2si', 'cvttps2dq')
CONTROL = ('ldmxcsr', 'stmxcsr', 'fldcw')
ROUNDING = ('roundss', 'roundsd', 'roundps', 'roundpd')


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 1

    data = open(argv[1], 'rb').read()
    pe = struct.unpack_from('<I', data, 0x3C)[0]
    sections_count = struct.unpack_from('<H', data, pe + 6)[0]
    optional_size = struct.unpack_from('<H', data, pe + 20)[0]
    optional = pe + 24
    image_base = struct.unpack_from('<Q', data, optional + 24)[0]
    sections = []

    for i in range(sections_count):
        entry = optional + optional_size + i * 40
        virtual_size, rva, raw_size, raw_offset = struct.unpack_from('<IIII', data, entry + 8)
        sections.append((rva, max(virtual_size, raw_size), raw_offset, raw_size))

    def offset_of(rva):
        for start, size, raw_offset, raw_size in sections:
            if start <= rva < start + size and rva - start < raw_size:
                return raw_offset + rva - start
        return None

    pdata_rva, pdata_size = struct.unpack_from('<II', data, optional + DATA_DIRECTORY_OFFSET + EXCEPTION_DIRECTORY * 8)
    pdata = offset_of(pdata_rva)
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    counts = collections.Counter()
    where = collections.defaultdict(set)

    for i in range(pdata_size // RUNTIME_FUNCTION_SIZE):
        begin, end, unwind = struct.unpack_from('<III', data, pdata + i * RUNTIME_FUNCTION_SIZE)
        offset = offset_of(begin)
        if offset is None:
            continue

        for address, size, mnemonic, operands in md.disasm_lite(data[offset:offset + end - begin], image_base + begin):
            key = mnemonic
            if mnemonic in ROUNDING:
                immediate = int(operands.split(',')[-1], 0)
                key = mnemonic + ('_mxcsr' if immediate & ROUND_USES_MXCSR else '_fixed')
            elif mnemonic not in MODE_DEPENDENT + TRUNCATING + CONTROL:
                continue
            counts[key] += 1
            where[key].add(image_base + begin)

    for key in sorted(counts):
        print('%-12s %6d in %5d functions' % (key, counts[key], len(where[key])))

    for key in sorted(counts):
        if key in MODE_DEPENDENT or key.endswith('_mxcsr') or key in CONTROL:
            print('%s: %s' % (key, ' '.join('%#x' % f for f in sorted(where[key]))))

    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
