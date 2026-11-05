#!/usr/bin/env python3
"""Flat profile from walk.c's RETCON_PROFILE samples: prof.py BINARY SAMPLES [N]"""
import sys, subprocess, bisect, collections
binary, path = sys.argv[1], sys.argv[2]
top = int(sys.argv[3]) if len(sys.argv) > 3 else 30
lines = open(path).read().split()
main = int(lines[1], 16)
syms = []
for l in subprocess.run(['nm', '-n', binary], capture_output=True, text=True).stdout.split('\n'):
    p = l.split()
    if len(p) == 3 and p[1] in 'tTwW': syms.append((int(p[0], 16), p[2]))
nmain = [a for a, n in syms if n == 'main'][0]
base = main - nmain
addrs = [a for a, _ in syms]
c = collections.Counter()
for x in lines[2:]:
    a = int(x, 16) - base
    i = bisect.bisect_right(addrs, a) - 1
    c[syms[i][1] if 0 <= i and a - addrs[i] < 1 << 20 else '(outside: libc...)'] += 1
total = sum(c.values())
print(f"{total} samples")
for n, k in c.most_common(top):
    print(f"{100*k/total:6.2f}% {k:7d}  {n}")
