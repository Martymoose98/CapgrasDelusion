"""rtti_vtables.py - list an MSVC x64 image's RTTI vtables with their entries and base classes.

    python rtti_vtables.py <image.exe> <out.tsv> [strings_out.tsv]

For every Complete Object Locator in the image (signature 1, self RVA matching) it finds the vtable that points at it
and writes one line per vtable:

    vtable_va <TAB> class <TAB> col_offset <TAB> bases (outermost first, ';'-separated) <TAB> count <TAB> entries

Entries are the function addresses in the vtable, in slot order, read until the first value that is not inside an
executable section or until the next vtable's locator slot. Class names are turned from '.?AVName@ns2@ns1@@' into
'ns1::ns2::Name'; template names are left as MSVC wrote them.

With a third argument it also writes every printable ASCII string of 4 or more characters in the non-executable
sections, as 'va <TAB> text', for grepping without a disassembler.

Written 2026-12-21 for docs/renderer.md. No third-party modules.
"""
import re
import struct
import sys

COL_SIGNATURE_X64 = 1
POINTER_SIZE = 8
MIN_STRING_LENGTH = 4
SECTION_EXECUTE = 0x20000000


class Image:
    def __init__(self, data):
        self.data = data
        pe = struct.unpack_from('<I', data, 0x3C)[0]
        number_of_sections = struct.unpack_from('<H', data, pe + 6)[0]
        optional_size = struct.unpack_from('<H', data, pe + 20)[0]
        optional = pe + 24
        self.image_base = struct.unpack_from('<Q', data, optional + 24)[0]
        self.sections = []
        table = optional + optional_size

        for i in range(number_of_sections):
            entry = table + i * 40
            name = data[entry:entry + 8].rstrip(b'\0').decode('latin-1')
            virtual_size, rva, raw_size, raw_offset = struct.unpack_from('<IIII', data, entry + 8)
            characteristics = struct.unpack_from('<I', data, entry + 36)[0]
            self.sections.append((name, rva, max(virtual_size, raw_size), raw_offset, raw_size, characteristics))

    def section_of(self, rva):
        for section in self.sections:
            if section[1] <= rva < section[1] + section[2]:
                return section
        return None

    def offset_of(self, rva):
        section = self.section_of(rva)
        if section is None or rva - section[1] >= section[4]:
            return None
        return section[3] + rva - section[1]

    def is_code(self, va):
        rva = va - self.image_base
        section = self.section_of(rva) if 0 <= rva < 1 << 32 else None
        return section is not None and section[5] & SECTION_EXECUTE != 0

    def u32(self, rva):
        offset = self.offset_of(rva)
        return None if offset is None else struct.unpack_from('<I', self.data, offset)[0]

    def u64(self, rva):
        offset = self.offset_of(rva)
        return None if offset is None else struct.unpack_from('<Q', self.data, offset)[0]

    def c_string(self, rva):
        offset = self.offset_of(rva)
        if offset is None:
            return None
        end = self.data.find(b'\0', offset)
        return self.data[offset:end].decode('latin-1')


def pretty_name(raw):
    """'.?AVPassGBuffer@rs@tp@@' -> 'tp::rs::PassGBuffer'; templates stay raw."""
    if raw is None or not raw.startswith('.?A') or '?$' in raw:
        return raw
    parts = raw[4:-2].split('@')
    return '::'.join(reversed(parts))


def read_type_name(image, type_rva):
    return pretty_name(image.c_string(type_rva + 2 * POINTER_SIZE))


def read_bases(image, class_rva):
    count = image.u32(class_rva + 8)
    array_rva = image.u32(class_rva + 12)
    if count is None or array_rva is None:
        return []
    bases = []

    for i in range(count):
        base_rva = image.u32(array_rva + 4 * i)
        if base_rva is None:
            break
        type_rva = image.u32(base_rva)
        bases.append(read_type_name(image, type_rva) if type_rva else '?')

    return bases


def find_locators(image):
    locators = {}

    for name, rva, size, raw_offset, raw_size, characteristics in image.sections:
        if characteristics & SECTION_EXECUTE:
            continue

        for offset in range(0, raw_size - 24, 4):
            signature, col_offset, cd_offset, type_rva, class_rva, self_rva = \
                struct.unpack_from('<IIIIII', image.data, raw_offset + offset)
            if signature == COL_SIGNATURE_X64 and self_rva == rva + offset and type_rva and class_rva:
                locators[image.image_base + rva + offset] = (col_offset, type_rva, class_rva)

    return locators


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 1

    image = Image(open(argv[1], 'rb').read())
    locators = find_locators(image)
    print('complete object locators:', len(locators))

    # Every pointer-aligned slot that holds a locator's address is the slot just before a vtable.
    meta_slots = {}

    for name, rva, size, raw_offset, raw_size, characteristics in image.sections:
        if characteristics & SECTION_EXECUTE:
            continue

        for offset in range(0, raw_size - POINTER_SIZE, POINTER_SIZE):
            value = struct.unpack_from('<Q', image.data, raw_offset + offset)[0]
            if value in locators:
                meta_slots[image.image_base + rva + offset] = value

    lines = []

    for slot_va in sorted(meta_slots):
        col_offset, type_rva, class_rva = locators[meta_slots[slot_va]]
        vtable_va = slot_va + POINTER_SIZE
        entries = []
        va = vtable_va

        while va not in meta_slots:
            value = image.u64(va - image.image_base)
            if value is None or not image.is_code(value):
                break
            entries.append(value)
            va += POINTER_SIZE

        bases = read_bases(image, class_rva)
        lines.append('%#x\t%s\t%#x\t%s\t%d\t%s' % (vtable_va, read_type_name(image, type_rva), col_offset,
                                                  ';'.join(bases[1:]), len(entries),
                                                  ' '.join('%#x' % e for e in entries)))

    with open(argv[2], 'w', encoding='utf-8') as f:
        f.write('\n'.join(lines) + '\n')
    print('vtables:', len(lines))

    if len(argv) > 3:
        strings = []

        for name, rva, size, raw_offset, raw_size, characteristics in image.sections:
            if characteristics & SECTION_EXECUTE:
                continue
            chunk = image.data[raw_offset:raw_offset + raw_size]

            for match in re.finditer(rb'[\x20-\x7e]{%d,}' % MIN_STRING_LENGTH, chunk):
                strings.append('%#x\t%s' % (image.image_base + rva + match.start(), match.group(0).decode('ascii')))

        with open(argv[3], 'w', encoding='utf-8') as f:
            f.write('\n'.join(strings) + '\n')
        print('strings:', len(strings))

    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
