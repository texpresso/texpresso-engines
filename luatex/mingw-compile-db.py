#!/usr/bin/env python3
"""The compile database of the MinGW build of LuaTeX (build-mingw) for the
analysis (boundary-args.py): for each unit of the native database
(build/compile_commands.json), the last compile of the cross compiler in
compile_commands-windows64.json, written to build-windows64/.

usage: mingw-compile-db.py LUATEX_SOURCE_DIR"""
import json, os, sys
root = os.path.abspath(sys.argv[1])
def key(f, build):
    f = os.path.normpath(f)
    if f.startswith(root + '/source/'): return 'S:' + f[len(root) + 8:]
    if f.startswith(root + '/' + build + '/'): return 'B:' + f[len(root) + len(build) + 2:]
    return None
native = json.load(open(os.path.join(root, 'build/compile_commands.json')))
want = {key(os.path.join(c['directory'], c['file']), 'build') for c in native}
last = {}
for c in json.load(open(os.path.join(root, 'compile_commands-windows64.json'))):
    args = c['arguments']
    # (not the pTeX variant of web2c's lib, nor the tools of the build)
    if 'mingw32' not in args[0] or '-c' not in args or '-DPTEX' in args: continue
    k = key(os.path.join(c['directory'], c['file']), 'build-windows64')
    if k in want: last[k] = c
missing = sorted(want - set(last))
if missing: sys.exit(f'no MinGW compile for: {missing}')
json.dump(list(last.values()), open(os.path.join(root, 'build-windows64/compile_commands.json'), 'w'), indent=1)
print(f'{len(last)} units')
