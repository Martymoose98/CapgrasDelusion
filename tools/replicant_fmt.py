"""replicant_fmt.py - readers for NieR Replicant ver.1.22474487139's data formats (Toylogic's "libtp" engine).

Written 2026-12-03 from the retail exe (IDA) and the retail data. Formats (docs/formats/):

    info.arc   one zstd frame -> BXON "tpArchiveFileParam": the archives and every file's place in them
    *.arc      zstd frames back to back; each file's frame starts on a 16-byte boundary
    PACK       version 4: imports, assets and files, each with a BXON header; a header part and a data part
    BXON       version 3: a typed document whose pointers are offsets relative to where they are stored
    tpGxTexHead  a texture's header (size, mips, format, the subresource table)

Needs a zstd decoder: Python 3.14+ has compression.zstd built in; older Pythons: `pip install zstandard`.
"""
import bisect
import fnmatch
import io
import os
import struct

# ---------------------------------------------------------------------------------------------------------------
# zstd
# ---------------------------------------------------------------------------------------------------------------
try:
    from compression import zstd as _stdzstd  # Python 3.14+
except ImportError:
    _stdzstd = None
try:
    import zstandard as _zstandard
except ImportError:
    _zstandard = None

if _stdzstd is None and _zstandard is None:
    raise SystemExit('replicant_fmt: no zstd decoder - use Python 3.14+ or run: pip install zstandard')


def zstd_frame(raw):
    """Decompress ONE zstd frame from the start of raw. Returns (bytes, compressed bytes used)."""
    if _zstandard is not None:
        dobj = _zstandard.ZstdDecompressor().decompressobj()
        out = dobj.decompress(raw)
        return out, len(raw) - len(dobj.unused_data)
    dobj = _stdzstd.ZstdDecompressor()
    out = dobj.decompress(raw)
    return out, len(raw) - len(dobj.unused_data)


def zstd_head(raw, size):
    """The first `size` decompressed bytes of the frame at the start of raw (cheap: stops early)."""
    if _zstandard is not None:
        with _zstandard.ZstdDecompressor().stream_reader(io.BytesIO(raw)) as reader:
            out = bytearray()
            while len(out) < size:
                chunk = reader.read(size - len(out))
                if not chunk:
                    break
                out += chunk
            return bytes(out)
    return _stdzstd.ZstdDecompressor().decompress(raw, max_length=size)


def zstd_all_frames(raw):
    """Every frame of raw, decompressed and joined (how the engine loads common.arc whole)."""
    out, pos = bytearray(), 0
    while pos < len(raw):
        part, used = zstd_frame(raw[pos:])
        if used <= 0:
            break
        out += part
        pos += used
    return bytes(out)


# ---------------------------------------------------------------------------------------------------------------
# Small helpers
# ---------------------------------------------------------------------------------------------------------------
def fnv1_32(text):
    """The engine's name hash: 32-bit FNV-1 (multiply, then xor) of the UTF-8 bytes. info.arc and PACK use it."""
    h = 0x811C9DC5
    for c in text.encode('utf-8'):
        h = (h * 0x01000193) & 0xFFFFFFFF
        h ^= c
    return h


def rel(buf, pos):
    """A libtp relative pointer: the s32 at pos, counted from pos itself. 0 = null."""
    v = struct.unpack_from('<i', buf, pos)[0]
    return pos + v if v else None


def cstr(buf, pos):
    if pos is None:
        return None
    end = buf.index(b'\0', pos)
    return buf[pos:end].decode('utf-8', 'replace')


# ---------------------------------------------------------------------------------------------------------------
# BXON
# ---------------------------------------------------------------------------------------------------------------
class Bxon:
    """BXON v3 header: 'BXON', u32 version (3), u32 type id, rel32 type name, rel32 data. Padding is '&' / '@'."""

    SIZE = 20

    def __init__(self, buf, base=0):
        if buf[base:base + 4] != b'BXON':
            raise ValueError('not BXON at 0x%X' % base)
        self.base = base
        self.version, self.type_id = struct.unpack_from('<II', buf, base + 4)
        self.type_name = cstr(buf, rel(buf, base + 12))
        self.data = rel(buf, base + 16)  # absolute offset of the payload in buf

    def __repr__(self):
        return 'BXON(%s, id=0x%08X, data=0x%X)' % (self.type_name, self.type_id, self.data or 0)


# ---------------------------------------------------------------------------------------------------------------
# PACK
# ---------------------------------------------------------------------------------------------------------------
class PackImport:
    def __init__(self, buf, o):
        self.hash = struct.unpack_from('<I', buf, o)[0]
        self.name = cstr(buf, rel(buf, o + 4))
        self.unknown = struct.unpack_from('<I', buf, o + 8)[0]


class PackEntry:
    """An asset (kind 'asset') or a file (kind 'file'): hash, name, its BXON header and, for files, its data."""

    def __init__(self, buf, o, kind):
        self.kind = kind
        self.hash = struct.unpack_from('<I', buf, o)[0]
        self.name = cstr(buf, rel(buf, o + 4))
        self.content_size = struct.unpack_from('<I', buf, o + 8)[0]
        self.content = rel(buf, o + 12)
        # The header blob is BXON for libtp's own formats, or a raw older format (Cavia-era KPK/CMF and others),
        # recognised here by its first four bytes.
        self.bxon, self.magic = None, None
        if self.content is not None:
            if buf[self.content:self.content + 4] == b'BXON':
                self.bxon = Bxon(buf, self.content)
            else:
                self.magic = buf[self.content:self.content + 4]
        last = struct.unpack_from('<I', buf, o + 16)[0]
        if kind == 'file':
            # Bit 31 set: the file has bytes in the PACK's data part, at (value & 0x7FFFFFFF) from the part's start.
            self.in_data = bool(last & 0x80000000)
            self.data_offset = (last & 0x7FFFFFFF) if self.in_data else None
            self.extra = None
        else:
            self.in_data, self.data_offset = False, None
            self.extra = rel(buf, o + 16)  # an asset's second blob (often a short length-prefixed string)
        self.data_size = None  # files: filled in by Pack

    @property
    def type_name(self):
        if self.bxon:
            return self.bxon.type_name
        if self.magic is not None:
            return 'raw ' + ''.join(chr(c) if 32 < c < 127 else '.' for c in self.magic)
        return '-'


class Pack:
    """PACK v4. Header part = everything up to header_size (kept in memory); data part = the rest (GPU data etc)."""

    ENTRY = 20

    def __init__(self, buf):
        if buf[:4] != b'PACK':
            raise ValueError('not a PACK')
        self.buf = buf
        (self.version, self.total_size, self.header_size, self.data_size,
         n_imp, _, n_asset, _, n_file, _) = struct.unpack_from('<IIIIIiIiIi', buf, 4)
        if self.version != 4:
            raise ValueError('PACK version %d (only 4 is known)' % self.version)
        p_imp, p_asset, p_file = rel(buf, 0x18), rel(buf, 0x20), rel(buf, 0x28)
        self.imports = [PackImport(buf, p_imp + 12 * i) for i in range(n_imp)] if n_imp else []
        self.assets = [PackEntry(buf, p_asset + self.ENTRY * i, 'asset') for i in range(n_asset)] if n_asset else []
        self.files = [PackEntry(buf, p_file + self.ENTRY * i, 'file') for i in range(n_file)] if n_file else []
        starts = sorted(f.data_offset for f in self.files if f.in_data)
        for f in self.files:
            if f.in_data:
                k = bisect.bisect_right(starts, f.data_offset)
                end = starts[k] if k < len(starts) else self.data_size
                f.data_size = end - f.data_offset

    def file_data(self, f):
        """The bytes a file owns in the data part (up to the next file's start), or b''."""
        if not f.in_data:
            return b''
        start = self.header_size + f.data_offset
        return self.buf[start:start + f.data_size]


# ---------------------------------------------------------------------------------------------------------------
# info.arc: tpArchiveFileParam
# ---------------------------------------------------------------------------------------------------------------
ARCHIVE_LOAD_KINDS = {0: 'whole (loaded and decompressed at boot)', 1: 'on demand', 2: 'streamed'}


class ArchiveFile:
    __slots__ = ('hash', 'name', 'offset16', 'compressed_size', 'header_size', 'data_size', 'archive', 'compressed')

    @property
    def offset(self):
        return self.offset16 * 16


class ArchiveIndex:
    """info.arc. Archive entry (12 bytes): rel32 name, u32 4, u8 load kind, 3 pad. File entry (28 bytes):
    u32 FNV-1 hash, rel32 name, u32 offset/16, u32 compressed size, u32 header-part size, u32 data-part size,
    u8 archive, u8 compressed, 2 pad. Files are sorted by hash (the engine binary-searches them)."""

    BXON_TYPE_ID = 0x276C7934  # what the engine checks (sub_14086F4C0), with version 3

    def __init__(self, info_path):
        self.folder = os.path.dirname(os.path.abspath(info_path))
        with open(info_path, 'rb') as f:
            raw = f.read()
        buf = zstd_frame(raw)[0] if raw[:4] == b'\x28\xb5\x2f\xfd' else raw
        bx = Bxon(buf)
        if bx.type_name != 'tpArchiveFileParam':
            raise ValueError('%s is %s, not tpArchiveFileParam' % (info_path, bx.type_name))
        d = bx.data
        n_arc, _, n_file, _ = struct.unpack_from('<IiIi', buf, d)
        p_arc, p_file = rel(buf, d + 4), rel(buf, d + 12)
        self.archives = []
        for i in range(n_arc):
            o = p_arc + 12 * i
            self.archives.append((cstr(buf, rel(buf, o)), struct.unpack_from('<I', buf, o + 4)[0], buf[o + 8]))
        self.files = []
        for i in range(n_file):
            o = p_file + 28 * i
            e = ArchiveFile()
            e.hash, _, e.offset16, e.compressed_size, e.header_size, e.data_size = struct.unpack_from('<IiIIII', buf, o)
            e.name = cstr(buf, rel(buf, o + 4))
            e.archive, e.compressed = buf[o + 24], buf[o + 25]
            self.files.append(e)
        self._hashes = [e.hash for e in self.files]
        self._whole = {}

    def find(self, name):
        h = fnv1_32(name)
        k = bisect.bisect_left(self._hashes, h)
        while k < len(self.files) and self.files[k].hash == h:
            if self.files[k].name == name:
                return self.files[k]
            k += 1
        return None

    def select(self, pattern=None):
        return [e for e in self.files if pattern is None or fnmatch.fnmatchcase(e.name, pattern)]

    def archive_path(self, e):
        return os.path.join(self.folder, self.archives[e.archive][0])

    def read(self, e):
        """The file's decompressed PACK bytes."""
        name, _, kind = self.archives[e.archive]
        if not e.compressed:
            # Stored inside a WHOLE archive (common.arc): the offset counts in the decompressed archive.
            if name not in self._whole:
                with open(self.archive_path(e), 'rb') as f:
                    self._whole[name] = zstd_all_frames(f.read())
            blob = self._whole[name]
            return blob[e.offset:e.offset + e.compressed_size]
        with open(self.archive_path(e), 'rb') as f:
            f.seek(e.offset)
            raw = f.read(e.compressed_size)
        return zstd_frame(raw)[0]

    def read_header_part(self, e):
        """Only the PACK's header part (cheap for big streamed files)."""
        if not e.compressed:
            return self.read(e)[:e.header_size]
        with open(self.archive_path(e), 'rb') as f:
            f.seek(e.offset)
            # zstd decodes front to back, so the header part never needs more than about its own size of input.
            raw = f.read(min(e.compressed_size, e.header_size + e.header_size // 4 + 65536))
        out = zstd_head(raw, e.header_size)
        if len(out) < e.header_size:  # pathological case: read it all
            with open(self.archive_path(e), 'rb') as f:
                f.seek(e.offset)
                out = zstd_head(f.read(e.compressed_size), e.header_size)
        return out


def find_info(path):
    """Accept the game folder, its data folder or an info.arc path."""
    for cand in (path, os.path.join(path, 'info.arc'), os.path.join(path, 'data', 'info.arc')):
        if os.path.isfile(cand):
            return cand
    raise SystemExit('no info.arc at or under %s' % path)


# ---------------------------------------------------------------------------------------------------------------
# Textures: tpGxTexHead
# ---------------------------------------------------------------------------------------------------------------
# tex format byte -> tp::rhi format (exe 0x140CE2D70) -> DXGI_FORMAT (exe sub_14079E270), joined here.
TEX_FORMAT_TO_DXGI = {
    0: 2, 1: 6, 2: 16, 3: 41, 4: 10, 5: 34, 6: 54, 7: 28, 8: 29, 9: 49, 10: 61, 11: 87, 12: 91, 13: 88, 14: 93,
    15: 71, 16: 72, 17: 74, 18: 75, 19: 77, 20: 78, 21: 80, 22: 83, 23: 95, 24: 96, 25: 98, 26: 99,
}
DXGI_NAMES = {
    2: 'R32G32B32A32_FLOAT', 6: 'R32G32B32_FLOAT', 16: 'R32G32_FLOAT', 41: 'R32_FLOAT', 10: 'R16G16B16A16_FLOAT',
    34: 'R16G16_FLOAT', 54: 'R16_FLOAT', 28: 'R8G8B8A8_UNORM', 29: 'R8G8B8A8_UNORM_SRGB', 49: 'R8G8_UNORM',
    61: 'R8_UNORM', 87: 'B8G8R8A8_UNORM', 91: 'B8G8R8A8_UNORM_SRGB', 88: 'B8G8R8X8_UNORM',
    93: 'B8G8R8X8_UNORM_SRGB', 71: 'BC1_UNORM', 72: 'BC1_UNORM_SRGB', 74: 'BC2_UNORM', 75: 'BC2_UNORM_SRGB',
    77: 'BC3_UNORM', 78: 'BC3_UNORM_SRGB', 80: 'BC4_UNORM', 83: 'BC5_UNORM', 95: 'BC6H_UF16', 96: 'BC6H_SF16',
    98: 'BC7_UNORM', 99: 'BC7_UNORM_SRGB',
}
# Bytes per 4x4 block for block formats; bytes per pixel otherwise.
DXGI_BLOCK_BYTES = {71: 8, 72: 8, 80: 8, 74: 16, 75: 16, 77: 16, 78: 16, 83: 16, 95: 16, 96: 16, 98: 16, 99: 16}
DXGI_PIXEL_BYTES = {2: 16, 6: 12, 16: 8, 41: 4, 10: 8, 34: 4, 54: 2, 28: 4, 29: 4, 49: 2, 61: 1, 87: 4, 91: 4,
                    88: 4, 93: 4}
TEX_DIMENSIONS = {0: '1D', 1: '2D', 2: '3D', 3: 'Cube'}


class TexHead:
    """tpGxTexHead payload: u32 width, height, depth, mips, data size; u32 data offset (bit 31 = in the data part);
    u8 kind, u8 format, u8 dimension, u8 flag; u32 subresource count; rel32 subresources (40 bytes each:
    u64 offset, u64 row pitch, u64 slice pitch, u32 width, height, depth, rows)."""

    def __init__(self, buf, bxon):
        if bxon.type_name != 'tpGxTexHead':
            raise ValueError('not a tpGxTexHead')
        d = bxon.data
        (self.width, self.height, self.depth, self.mips, self.size, data_word) = struct.unpack_from('<6I', buf, d)
        self.kind, self.format, self.dimension, self.flag = buf[d + 24:d + 28]
        self.data_offset = data_word & 0x7FFFFFFF
        self.subresource_count = struct.unpack_from('<I', buf, d + 28)[0]
        p = rel(buf, d + 32)
        self.subresources = []
        for i in range(self.subresource_count if p else 0):
            off, row, slc, w, h, dep, rows = struct.unpack_from('<QQQIIII', buf, p + 40 * i)
            self.subresources.append((off, row, slc, w, h, dep, rows))
        self.dxgi = TEX_FORMAT_TO_DXGI.get(self.format)

    def describe(self):
        return '%dx%dx%d %s %s, %d mips, %d subresources, %d bytes' % (
            self.width, self.height, self.depth, TEX_DIMENSIONS.get(self.dimension, '?%d' % self.dimension),
            DXGI_NAMES.get(self.dxgi, 'tex format %d' % self.format), self.mips, self.subresource_count, self.size)

    def tight_row_bytes(self, w):
        if self.dxgi in DXGI_BLOCK_BYTES:
            return max(1, (w + 3) // 4) * DXGI_BLOCK_BYTES[self.dxgi]
        return w * DXGI_PIXEL_BYTES[self.dxgi]

    def to_dds(self, data):
        """A DDS (DX10 header) holding every subresource, repacked tightly (the game pads rows to its pitch)."""
        if self.dxgi is None or (self.dxgi not in DXGI_BLOCK_BYTES and self.dxgi not in DXGI_PIXEL_BYTES):
            raise ValueError('unknown tex format %d' % self.format)
        body = bytearray()
        for off, row, slc, w, h, dep, rows in self.subresources:  # offsets count from the texture's own data
            tight = self.tight_row_bytes(w)
            for z in range(max(1, dep)):
                for r in range(rows):
                    start = off + z * slc + r * row
                    body += data[start:start + tight]
        cube = self.dimension == 3
        is3d = self.dimension == 2
        array = 1
        if not is3d:
            per = max(1, self.mips)
            array = max(1, self.subresource_count // per)
            if cube:
                array = max(1, array // 6)
        flags = 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000 | (0x800000 if is3d else 0)  # caps|height|width|pixelformat|mips
        if self.dxgi in DXGI_BLOCK_BYTES:
            flags |= 0x80000  # linear size
            pitch = len(body)
        else:
            flags |= 0x8
            pitch = self.tight_row_bytes(self.width)
        caps = 0x1000 | 0x8 | 0x400000  # texture | complex | mipmap
        caps2 = (0xFE00 if cube else 0) | (0x200000 if is3d else 0)
        hdr = struct.pack('<4sIIIIIII44xII4sIIIII', b'DDS ', 124, flags, self.height, self.width, pitch,
                          self.depth if is3d else 0, max(1, self.mips), 32, 0x4, b'DX10', 0, 0, 0, 0, 0)
        hdr += struct.pack('<IIII', caps, caps2, 0, 0) + b'\0' * 4
        dim = {0: 2, 1: 3, 2: 4, 3: 3}[self.dimension]  # D3D10_RESOURCE_DIMENSION
        dx10 = struct.pack('<IIIII', self.dxgi, dim, 0x4 if cube else 0, array, 0)
        return hdr + dx10 + bytes(body)
