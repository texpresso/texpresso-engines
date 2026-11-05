#!/usr/bin/env python3
"""Print the boundary arguments for the LuaTeX compartment: its units, grouped
by preprocessor flags, from compile_commands.json.

usage: boundary-args.py BUILD_DIR

With WALK=1, the build of the random walk (walk.c): the patched sources
are taken from PATCHED (made by build-retcon: lua53/, a copy of the Lua
sources with lua53.patch, and the files of luatexdir.patch). With TREE, a
patched copy of luatexdir (the input clock): its files and its include
directories replace those of the original."""
import json, os, sys, collections
build = sys.argv[1]
cc = json.load(open(os.path.join(build, 'compile_commands.json')))
# web2c's lib: the members that LuaTeX links (its main is luatex.c's)
lib_compartment = ('openclose.c', 'setupvar.c', 'uexit.c', 'usage.c', 'zround.c')
lib_outside = ()
# the standalone Lua interpreter and compiler, not part of LuaTeX
lua_programs = ('lua.c', 'luac.c')
def in_lib(f): return '/texk/web2c/lib/' in f
def outside_unit(f): return in_lib(f) and os.path.basename(f) in lib_outside
def compartment_unit(f):
    if not f.endswith('.c'): return False
    if in_lib(f): return os.path.basename(f) in lib_compartment
    if '/lua53/' in f and os.path.basename(f) in lua_programs: return False
    if '/luaffi/' in f and os.environ.get('FFI') != '1': return False  # FFI: native calls
    if os.path.basename(f) in ('ctangle.c', 'ctangleboot.c', 'cweb.c', 'cwebboot.c'): return False
    return True
def pp_flags(args):
    flags, i = [], 0
    while i < len(args):
        a = args[i]
        if a in ('-I', '-D', '-U', '-iquote', '-isystem'):
            flags += [a, args[i + 1]]; i += 2; continue
        if a[:2] in ('-I', '-D', '-U') and len(a) > 2: flags += [a[:2], a[2:]]
        i += 1
    # relative include directories are relative to the compile directory
    return flags
# WALK=1: the build of the random walk, with the patched files of patched/
walk = os.environ.get('WALK') == '1'
patched = os.environ.get('PATCHED', '')
tree = os.environ.get('TREE', '')
orig = next((f[:f.index('/luatexdir/') + len('/luatexdir')] for f in
             (os.path.normpath(os.path.join(c['directory'], c['file'])) for c in cc)
             if '/texk/web2c/luatexdir/' in f), None)
def in_tree(x):
    """x under the original luatexdir, mapped into the copy"""
    if tree and orig and (x == orig or x.startswith(orig + '/')): return tree + x[len(orig):]
    return x
lua_copy = os.path.join(patched, 'lua53')
lua_src = None
for c in cc:
    f = os.path.normpath(os.path.join(c['directory'], c['file']))
    if f.endswith('/lua53-src/src/lapi.c'): lua_src = os.path.dirname(f)
groups = collections.OrderedDict()
outside = collections.OrderedDict()
for c in cc:
    f = os.path.normpath(os.path.join(c['directory'], c['file']))
    if not (compartment_unit(f) or outside_unit(f)): continue
    flags = pp_flags(c['arguments'][1:])
    flags = [os.path.normpath(os.path.join(c['directory'], x)) if flags[i - 1] in ('-I', '-iquote', '-isystem') and not os.path.isabs(x) else x
             for i, x in enumerate(flags)]
    if walk and compartment_unit(f):
        # the deterministic hashes of Lua; its cache of C strings, indexed by
        # their addresses, of one entry; and the driver's own main
        flags += ['-D', 'luai_makeseed()=0', '-D', 'STRCACHE_N=1', '-D', 'STRCACHE_M=1']
        # Lua patched (patched/lua53.patch): its sources and headers are
        # those of the copy patched/lua53, with the volatile thread state
        if os.environ.get('LUA_PATCH', '1') == '1':
            flags = [lua_copy if x == lua_src else x for x in flags]
            flags += ['-D', 'RETCON_TRAIL_VOLATILE']
            if os.path.dirname(f) == lua_src: f = os.path.join(lua_copy, os.path.basename(f))
        if f.endswith('/luatexdir/luatex.c'): flags += ['-D', 'main=luatex_main']
        p = os.path.join(patched, os.path.basename(f))
        if tree:
            # every unit: the headers of luatexdir are those of the copy
            flags = [in_tree(x) for x in flags]; f = in_tree(f)
        elif f.endswith(('/luatexdir/tex/maincontrol.c', '/luatexdir/lua/luastuff.c',
                       '/luatexdir/luapeg/lpeg.c')) and os.path.exists(p):
            # the quoted includes of the original directory
            flags = ['-iquote', os.path.dirname(f)] + flags; f = p
    (groups if compartment_unit(f) else outside).setdefault(tuple(flags), []).append(f)
out = []
for flags, files in groups.items():
    out += ['-reset-flags'] + list(flags) + sorted(files)
if outside: out.append('-outside')
for flags, files in outside.items():
    out += ['-reset-flags'] + list(flags) + sorted(files)
print('\n'.join(out))
print(f'{sum(len(v) for v in groups.values())} compartment units in {len(groups)} flag groups, {sum(len(v) for v in outside.values())} outside', file=sys.stderr)
