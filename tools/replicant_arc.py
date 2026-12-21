"""replicant_arc.py - list and extract NieR Replicant ver.1.22474487139's archives (info.arc + *.arc).

    python replicant_arc.py list    <game or data folder | info.arc> [pattern]
    python replicant_arc.py extract <game or data folder | info.arc> <out folder> [pattern] [--limit N]
    python replicant_arc.py hash    <name> ...            the engine's FNV-1 hash of a file name
    python replicant_arc.py stats   <game or data folder | info.arc>

Each extracted file is the decompressed PACK, written as <out>/<name>.pack (names keep their folders, e.g.
chara/boss/tkh/tkh020/msh_tkh020.pack). Patterns are shell globs on the name ("motion/npc/*", "*tex_*").
The DLC has its own index: point the tool at dlc/dlc01/info.arc.
Needs zstd: Python 3.14+, or `pip install zstandard`.
"""
import collections
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import replicant_fmt as fmt  # noqa: E402


def cmd_list(args):
    index = fmt.ArchiveIndex(fmt.find_info(args[0]))
    pattern = args[1] if len(args) > 1 else None
    print('%-12s %12s %10s %10s %10s  %s' % ('archive', 'offset', 'packed', 'header', 'data', 'name'))
    for e in index.select(pattern):
        print('%-12s %12d %10d %10d %10d  %s' % (index.archives[e.archive][0], e.offset, e.compressed_size,
                                                e.header_size, e.data_size, e.name))


def cmd_stats(args):
    index = fmt.ArchiveIndex(fmt.find_info(args[0]))
    print('archives:')
    for i, (name, unknown, kind) in enumerate(index.archives):
        n = sum(1 for e in index.files if e.archive == i)
        print('  %d %-14s %-42s %6d files' % (i, name, fmt.ARCHIVE_LOAD_KINDS.get(kind, kind), n))
    tops = collections.Counter(e.name.split('/')[0] for e in index.files)
    print('top folders:', ', '.join('%s %d' % kv for kv in tops.most_common()))


def cmd_extract(args):
    limit = None
    if '--limit' in args:
        k = args.index('--limit')
        limit = int(args[k + 1])
        del args[k:k + 2]
    index = fmt.ArchiveIndex(fmt.find_info(args[0]))
    out = args[1]
    pattern = args[2] if len(args) > 2 else None
    chosen = index.select(pattern)[:limit]
    for n, e in enumerate(chosen, 1):
        data = index.read(e)
        path = os.path.join(out, *e.name.split('/')) + '.pack'
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'wb') as f:
            f.write(data)
        if n % 200 == 0 or n == len(chosen):
            print('%d / %d  %s' % (n, len(chosen), e.name))


def cmd_hash(args):
    for name in args:
        print('0x%08X  %s' % (fmt.fnv1_32(name), name))


def main(argv):
    commands = {'list': cmd_list, 'extract': cmd_extract, 'hash': cmd_hash, 'stats': cmd_stats}
    if len(argv) < 3 or argv[1] not in commands:
        print(__doc__)
        return 1
    commands[argv[1]](argv[2:])
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
