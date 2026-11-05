#!/usr/bin/env python3
"""The sections of a boundary report (report.txt of build-kernel): their
counts, or with two reports, what changed between them, section by
section (an import of a new LuaTeX against the previous one).

usage: report-diff.py REPORT [OLD_REPORT]

Each section is a line "Title (N):" followed by its entries, indented by
two spaces (their details by more). An entry is named by the function of
its prototype, or by what precedes its first ';'.
"""
import re, sys

HEAD = re.compile(r'^(\S.*) \((\d+)\):$')


def name(entry):
    m = re.search(r'(\w+)\s*\(', entry)
    if m and not entry.startswith(('variable ', 'function ')):
        return m.group(1)
    return entry.split(';')[0].strip()


def sections(path):
    out, current = {}, None
    with open(path) as f:
        first = f.readline().rstrip('\n')
        for line in f:
            line = line.rstrip('\n')
            m = HEAD.match(line)
            if m:
                current = out.setdefault(m.group(1), [])
            elif not line.startswith(' '):
                current = None
            elif current is not None and not line.startswith('   '):
                current.append(name(line.strip()))
    return first, out


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__.split('\n\n')[1])
    first, new = sections(sys.argv[1])
    print(first)
    if len(sys.argv) == 2:
        for title, entries in new.items():
            print(f'  {title}: {len(entries)}')
        return
    old_first, old = sections(sys.argv[2])
    if old_first != first:
        print(f'  (was: {old_first})')
    for title in list(new) + [t for t in old if t not in new]:
        a, b = old.get(title, []), new.get(title, [])
        added = sorted(set(b) - set(a))
        removed = sorted(set(a) - set(b))
        change = f'{len(a)} -> {len(b)}' if len(a) != len(b) else str(len(b))
        print(f'  {title}: {change}')
        for sign, names in (('+', added), ('-', removed)):
            for n in names[:20]:
                print(f'      {sign} {n}')
            if len(names) > 20:
                print(f'      {sign} ... {len(names) - 20} more')


if __name__ == '__main__':
    main()
