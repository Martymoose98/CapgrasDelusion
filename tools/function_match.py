"""function_match.py - count functions two x64 images share, by a position-independent hash of their instructions.

    python function_match.py <image_a.exe> <ranges_a.tsv> <image_b.exe> [min_bytes] [loose]

Every function range in each image's exception directory (.pdata) is disassembled with capstone and normalised:
rip-relative displacements, call / jump targets and immediates of 0x10000 or more (addresses) are replaced by
placeholders; registers, stack offsets, field offsets and small constants are kept. Two functions match when their
normalised instruction streams are identical. Functions shorter than min_bytes (default 32) are left out, because short
stubs match by chance. With "loose" only the mnemonic sequence is compared (registers and offsets ignored), which
survives register-allocation and layout differences between compiler builds but also lets unrelated code collide.

ranges_a.tsv names image A's libraries: one "start<TAB>end<TAB>name" line per address range (hex). The report gives,
per library of image A, the functions and bytes that have an identical twin anywhere in image B.

Leaf functions have no .pdata entry and are not counted; a function split into chunks counts per chunk. Different
compiler builds or flags change code without changing source, so a miss does not prove the source changed - the count
is a lower bound on shared code.

Written 2026-12-21 for docs/startup_and_entities.md. Needs the capstone module.
"""
import collections
import hashlib
import re
import struct
import sys

import capstone

EXCEPTION_DIRECTORY = 3
DATA_DIRECTORY_OFFSET = 112
RUNTIME_FUNCTION_SIZE = 12
ADDRESS_IMMEDIATE_FLOOR = 0x10000
DEFAULT_MIN_BYTES = 32
BRANCHES = ('call', 'jmp')
RIP_OPERAND = re.compile(r'\[rip [+-] 0x[0-9a-f]+\]')
HEX_NUMBER = re.compile(r'0x[0-9a-f]+')


def load_functions(path):
    data = open(path, 'rb').read()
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
    functions = []

    for i in range(pdata_size // RUNTIME_FUNCTION_SIZE):
        begin, end, unwind = struct.unpack_from('<III', data, pdata + i * RUNTIME_FUNCTION_SIZE)
        offset = offset_of(begin)
        if offset is not None:
            functions.append((image_base + begin, data[offset:offset + end - begin]))

    return functions


def normalise(code, address, loose=False):
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
    parts = []

    for insn_address, size, mnemonic, operands in md.disasm_lite(code, address):
        if loose:
            parts.append(mnemonic)
            continue
        if mnemonic in BRANCHES or mnemonic.startswith('j') or mnemonic.startswith('loop'):
            operands = HEX_NUMBER.sub('T', operands)
        else:
            operands = RIP_OPERAND.sub('[rip]', operands)
            operands = HEX_NUMBER.sub(lambda m: 'N' if int(m.group(0), 16) >= ADDRESS_IMMEDIATE_FLOOR else m.group(0),
                                      operands)
        parts.append(mnemonic + ' ' + operands)

    return hashlib.sha1('\n'.join(parts).encode()).hexdigest()


def main(argv):
    if len(argv) < 4:
        print(__doc__)
        return 1

    min_bytes = int(argv[4]) if len(argv) > 4 else DEFAULT_MIN_BYTES
    loose = len(argv) > 5 and argv[5] == 'loose'
    ranges = []

    for line in open(argv[2]):
        if line.strip() and not line.startswith('#'):
            start, end, name = line.rstrip('\n').split('\t')
            ranges.append((int(start, 16), int(end, 16), name))

    def library_of(address):
        for start, end, name in ranges:
            if start <= address < end:
                return name
        return '(unassigned)'

    hashes_b = collections.Counter(normalise(code, address, loose)
                                   for address, code in load_functions(argv[3]) if len(code) >= min_bytes)
    totals = collections.defaultdict(lambda: [0, 0, 0, 0])   # functions, bytes, matched functions, matched bytes

    for address, code in load_functions(argv[1]):
        if len(code) < min_bytes:
            continue
        row = totals[library_of(address)]
        row[0] += 1
        row[1] += len(code)
        if normalise(code, address, loose) in hashes_b:
            row[2] += 1
            row[3] += len(code)

    print('library\tfunctions\tbytes\tmatched functions\tmatched bytes\tshare of bytes')
    for name in sorted(totals):
        functions, size, matched, matched_size = totals[name]
        print('%s\t%d\t%d\t%d\t%d\t%.1f%%' % (name, functions, size, matched, matched_size,
                                             100.0 * matched_size / size if size else 0.0))

    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
