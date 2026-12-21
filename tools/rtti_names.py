"""rtti_names.py - list an MSVC image's RTTI type names and count them by namespace.

    python rtti_names.py <image.exe> <out.txt>

Scans the raw file for MSVC type-descriptor names (".?AV...@@", ".?AU...@@", ".?AW...@@"), writes them sorted to
out.txt and prints the 60 biggest namespaces. Used for docs/engine_comparison.md (Replicant 5,510 names, Automata's
v1.02 image 2,654). Works on packed images too as long as .rdata is not encrypted. No third-party modules.
"""
import collections
import re
import sys


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 1
    data = open(argv[1], 'rb').read()
    names = sorted(set(m.group(0).decode('latin-1')
                       for m in re.finditer(rb'\.\?A[VUW][A-Za-z0-9_@?$<>]{2,200}?@@', data)))
    print('RTTI type names:', len(names))
    by_ns = collections.Counter()
    for n in names:
        parts = n[4:-2].split('@')           # Class@ns1@ns2: innermost first
        if parts[0].startswith('?$'):        # template instances are counted under their template elsewhere
            continue
        by_ns['::'.join(reversed(parts[1:])) if len(parts) > 1 else '(global)'] += 1
    for ns, count in by_ns.most_common(60):
        print('%5d %s' % (count, ns))
    with open(argv[2], 'w') as f:
        f.write('\n'.join(names))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
