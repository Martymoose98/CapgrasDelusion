"""replicant_pack.py - look inside NieR Replicant ver.1.22474487139 PACK files (and turn textures into DDS).

    python replicant_pack.py info    <file.pack>
    python replicant_pack.py extract <file.pack> <out folder>
    python replicant_pack.py census  <game or data folder | info.arc> [pattern] [--csv out.csv]

info     the header sizes, the imports (other PACKs this one needs), the assets and the files, each with its BXON type.
extract  writes every asset/file header as <name>.<type>.bxon (or <name>.header for a raw older format), every file's data-part bytes as <name>.bin, and every
         texture (tpGxTexHead) as <name>.dds (DX10 header; texconv / RenderDoc / Paint.NET's DDS plug-in open it).
census   reads only the header part of every PACK in the game and counts the BXON types and name extensions -
         the table in docs/formats/asset_catalogue.md came from it.
Needs zstd: Python 3.14+, or `pip install zstandard`.
"""
import collections
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import replicant_fmt as fmt  # noqa: E402


def load(path):
    with open(path, 'rb') as f:
        return fmt.Pack(f.read())


def ext_of(name):
    base = name.rsplit('/', 1)[-1]
    return base.split('.', 1)[1] if '.' in base else '(none)'


def cmd_info(args):
    pack = load(args[0])
    print('PACK v%d: %d bytes = header part %d + data part %d' % (pack.version, pack.total_size, pack.header_size,
                                                                   pack.data_size))
    for imp in pack.imports:
        print('  import  %08X %s' % (imp.hash, imp.name))
    for e in pack.assets + pack.files:
        where = ''
        if e.kind == 'file' and e.in_data:
            where = ' data +0x%X (%d bytes)' % (e.data_offset, e.data_size)
        print('  %-6s %08X %-48s %-28s%s' % (e.kind, e.hash, e.name, e.type_name, where))
        if e.bxon and e.bxon.type_name == 'tpGxTexHead':
            print('         ' + fmt.TexHead(pack.buf, e.bxon).describe())


def cmd_extract(args):
    pack = load(args[0])
    out = args[1]
    os.makedirs(out, exist_ok=True)
    for e in pack.assets + pack.files:
        safe = e.name.replace('/', '_')
        if e.content is not None:
            end = e.content + e.content_size
            suffix = '%s.bxon' % e.bxon.type_name if e.bxon else 'header'
            with open(os.path.join(out, '%s.%s' % (safe, suffix)), 'wb') as f:
                f.write(pack.buf[e.content:end])
        if e.kind == 'file' and e.in_data:
            data = pack.file_data(e)
            with open(os.path.join(out, safe + '.bin'), 'wb') as f:
                f.write(data)
            if e.bxon and e.bxon.type_name == 'tpGxTexHead':
                tex = fmt.TexHead(pack.buf, e.bxon)
                try:
                    dds = tex.to_dds(data)
                except ValueError as err:
                    print('  %s: %s' % (e.name, err))
                    continue
                base = safe[:-5] if safe.endswith('.rtex') else safe
                with open(os.path.join(out, base + '.dds'), 'wb') as f:
                    f.write(dds)
                print('  %s -> %s.dds (%s)' % (e.name, base, tex.describe()))


def cmd_census(args):
    csv_path = None
    if '--csv' in args:
        k = args.index('--csv')
        csv_path = args[k + 1]
        del args[k:k + 2]
    index = fmt.ArchiveIndex(fmt.find_info(args[0]))
    pattern = args[1] if len(args) > 1 else None
    chosen = index.select(pattern)
    kinds = collections.Counter()      # (asset|file, bxon type, extension) -> count
    folders = collections.defaultdict(collections.Counter)
    textures = collections.Counter()
    rows, bad = [], 0
    for n, e in enumerate(chosen, 1):
        try:
            pack = fmt.Pack(index.read_header_part(e))
        except Exception as err:  # noqa: BLE001 - a census keeps going and reports
            bad += 1
            print('  BAD %s: %s' % (e.name, err))
            continue
        top = '/'.join(e.name.split('/')[:2])
        for x in pack.assets + pack.files:
            t = x.type_name
            kinds[(x.kind, t, ext_of(x.name))] += 1
            folders[t][top.split('/')[0]] += 1
            if t == 'tpGxTexHead':
                tex = fmt.TexHead(pack.buf, x.bxon)
                textures[fmt.DXGI_NAMES.get(tex.dxgi, 'fmt%d' % tex.format)] += 1
            rows.append((e.name, x.kind, x.name, t, x.data_size or 0))
        if n % 2000 == 0:
            print('  %d / %d' % (n, len(chosen)), file=sys.stderr)
    print('%d PACKs read, %d failed' % (len(chosen) - bad, bad))
    print('\n%-6s %-34s %-22s %7s   top folders' % ('kind', 'BXON type', 'name extension', 'count'))
    for (kind, t, ext), c in sorted(kinds.items(), key=lambda kv: (-kv[1], kv[0])):
        print('%-6s %-34s %-22s %7d   %s' % (kind, t, ext, c, ', '.join('%s %d' % f for f in folders[t].most_common(4))))
    print('\ntexture formats:', ', '.join('%s %d' % kv for kv in textures.most_common()))
    if csv_path:
        with open(csv_path, 'w', encoding='utf-8') as f:
            f.write('pack,kind,name,bxon_type,data_bytes\n')
            for r in rows:
                f.write('%s,%s,%s,%s,%d\n' % r)


def main(argv):
    commands = {'info': cmd_info, 'extract': cmd_extract, 'census': cmd_census}
    if len(argv) < 3 or argv[1] not in commands:
        print(__doc__)
        return 1
    commands[argv[1]](argv[2:])
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
