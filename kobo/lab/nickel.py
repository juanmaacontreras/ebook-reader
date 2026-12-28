#!/usr/bin/env python3
"""Looks inside Kobo's program, to know what to take or call before writing it (../src/main.cc, ../src/nickel).

nickel.py find WORDS…     the functions whose name has all of them; * = the program calls it by its table, so it can be taken
nickel.py calls FUNCTION  what it calls and the texts it names, in order; -v: every instruction
nickel.py who FUNCTION…   the functions that call it

FUNCTION: its name in the file (what `find` gives), or 0xADDRESS. Needs binutils and llvm-objdump, and what setup.sh brings."""
import array, bisect, os, pickle, re, struct, subprocess, sys

LAB = os.environ.get('ATRIL_LAB') or os.path.expanduser('~/.cache/atril-kobo')
LIB, KEPT = f'{LAB}/rootfs/usr/local/Kobo/libnickel.so.1.0.0', f'{LAB}/nickel.tables'
sh = lambda *a, **k: subprocess.run(a, capture_output=True, text=True, **k).stdout
data = open(LIB, 'rb').read()
word = lambda at: struct.unpack_from('<I', data, at)[0]


def readable(names):
    return dict(zip(names, sh('c++filt', input='\n'.join(names)).split('\n')))


# Its functions by address, the entries of its table of calls (each leads to the slot of a name), and where each section is.
def tables():
    if os.path.exists(KEPT): return pickle.load(open(KEPT, 'rb'))
    funcs = {}; slots = {}; parts = {}; table = {}
    for l in sh('nm', '-D', LIB).split('\n'):
        p = l.split()
        if len(p) == 3: funcs.setdefault(int(p[0], 16) & ~1, p[2])
    for l in sh('readelf', '-rW', LIB).split('\n'):
        p = l.split()
        if len(p) >= 5 and 'JUMP_SLOT' in p[2]: slots[int(p[0], 16)] = p[4].split('@')[0]
    for l in sh('readelf', '-SW', LIB).split('\n'):
        m = re.match(r'\s*\[\s*\d+\]\s+(\S+)\s+\S+\s+([0-9a-f]+)\s+([0-9a-f]+)\s+([0-9a-f]+)', l)
        if m: parts[m[1]] = tuple(int(x, 16) for x in m.groups()[1:])
    at, off, size = parts['.plt']; i = 0
    turned = lambda v: ((v & 255) >> (r := (v >> 8 & 15) * 2) | (v & 255) << (32 - r)) & 0xffffffff if v >> 8 & 15 else v & 255
    while i + 12 <= size:                                  # add ip, pc, #…; add ip, ip, #…; ldr pc, [ip, #…]!
        a, b, c = struct.unpack_from('<3I', data, off + i)
        slot = (at + i + 8 + turned(a & 0xfff) + turned(b & 0xfff) & 0xffffffff) + (c & 0xfff)
        if a & 0xfffff000 == 0xe28fc000 and slot in slots: table[at + i] = table[at + i - 4] = slots[slot]; i += 12
        else: i += 4
    pickle.dump((funcs, table, parts), open(KEPT, 'wb')); return funcs, table, parts


funcs, table, parts = tables(); starts = sorted(funcs); named = {v: k for k, v in funcs.items()}


def place(address): return next((address - a + o for a, o, n in parts.values() if a and a <= address < a + n), None)


def text(address):
    o = place(address)
    if o is None: return None
    s = data[o:data.index(b'\0', o)]
    return s.decode() if len(s) > 1 and all(32 <= c < 127 or c in (9, 10, 13) for c in s) else None


def find(*words):
    names = readable(list(funcs.values())); taken = set(table.values())
    for n, d in sorted(names.items(), key=lambda x: x[1]):
        if all(w.lower() in d.lower() for w in words): print('*' if n in taken else ' ', d[:150], '\n     ', n)


def calls(name, every=False):
    a = int(name, 16) & ~1 if name.startswith('0x') else named[name]; end = min(a + 6000, starts[bisect.bisect_right(starts, a)]); out = []; held = {}
    for l in sh('llvm-objdump', '-d', '--triple=thumbv7-linux-gnueabihf', '--no-show-raw-insn', f'--start-address={a}', f'--stop-address={end}', LIB).split('\n'):
        m = re.match(r'\s*([0-9a-f]+):\s+(.*)', l)
        if not m: continue
        at, t = int(m[1], 16), re.sub(r'\s+', ' ', re.sub(r'<_Z[^>]*>( @ imm = \S+)?', '', m[2])); said = called = None
        if q := re.search(r'\bblx? 0x([0-9a-f]+)|\bb(?:\.w)? 0x([0-9a-f]+)', t): x = int(q[1] or q[2], 16); called = table.get(x) or (None if a <= x < end else funcs.get(x & ~1))
        if q := re.search(r'^ldr(?:\.w)? (\w+), \[pc, .*@ 0x([0-9a-f]+)', t): o = place(int(q[2], 16)); held[q[1]] = word(o) if o else None
        elif (q := re.match(r'add (\w+), pc', t)) and held.get(q[1]) is not None: said = text(held.pop(q[1]) + at + 4 & 0xffffffff)
        out.append((at, t, called, said))
    names = readable([c for _, _, c, _ in out if c])
    for at, t, called, said in out:
        what = names[called][:160] if called else repr(said) if said else ''
        if every: print(f'{at:x}: {t[:90]}' + (f'   <<< {what}' if what else ''))
        elif what: print(f'{at:x} {what}')


def who(*wanted):
    a, o, n = parts['.text']; w = array.array('H'); w.frombytes(data[o:o + (n & ~1)]); found = {}
    goal = {x: s for x, s in table.items() if s in wanted}; goal.update({x: s for x, s in funcs.items() if s in wanted})
    for i in range(len(w) - 1):                            # every bl, blx and b.w of the program
        h, g = w[i], w[i + 1]; k = g & 0xd000
        if h & 0xf800 != 0xf000 or k not in (0xd000, 0xc000, 0x9000): continue
        s = h >> 10 & 1; by = s << 24 | (1 - (g >> 13 & 1 ^ s)) << 23 | (1 - (g >> 11 & 1 ^ s)) << 22 | (h & 0x3ff) << 12 | (g & 0x7ff) << 1
        if s: by -= 1 << 25
        pc = a + 2 * i + 4; to = (pc & ~3) + (by & ~3) if k == 0xc000 else pc + by
        if s := goal.get(to) or goal.get(to & ~1): found.setdefault(s, set()).add(funcs[starts[bisect.bisect_right(starts, a + 2 * i) - 1]])
    names = readable(list({x for f in found.values() for x in f} | set(wanted)))
    for s in wanted: print(names[s]); [print('   ', names[f][:150], '\n       ', f) for f in sorted(found.get(s, ()), key=names.get)]


if __name__ == '__main__':
    what, *rest = sys.argv[1:] or ['']; every = '-v' in rest; rest = [r for r in rest if r != '-v']
    if what == 'find' and rest: find(*rest)
    elif what == 'calls' and rest: calls(rest[0], every)
    elif what == 'who' and rest: who(*rest)
    else: print(__doc__)
