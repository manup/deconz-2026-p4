#!/usr/bin/env python3
"""Where the program's memory goes: src/'s static storage to scale, coloured by form.

Every size is the compiler's: the script compiles each src/ file the program links (read from
CMakeLists.txt) to assembly and takes the size of every zero-filled static from it. A region
the figure names that is no longer there stops the figure.

    python3 diagrams/memory-map.py --root <deconz-2026-p4>    # images/memory-map.png
Brief: memory-map.brief.md
"""

import concurrent.futures
import glob
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = figure.PAGE
X0, X1 = MX, W - MX
BAR = 46
MIB = 1024.0 * 1024.0

# form -> (fill kind, legend words)
FORMS = {
    'arena': ('amb', 'an arena: taken front to back, given back by rewinding'),
    'table': ('blk', 'fixed tables and buffers'),
    'lent': ('band', 'lent between threads'),
    'heap': ('keep', "a library's own heap"),
    'gap': ('gap', ''),
}

# (file, static) -> (region, form, owner); a region may gather several statics
REGIONS = [
    ('src/app/main.c', 's_ddfArenaStorage', 'DDF arena', 'arena', 'core'),
    ('src/store/sql.c', 's_heap', "SQLite's heap", 'heap', 'store'),
    ('src/core/core_actor.c', 's_coreActor', 'model and devices', 'table', 'core'),
    ('src/app/main.c', 's_ddfReader', 'DDF compiles', 'table', 'core'),
    ('src/app/main.c', 's_ddfLoad', 'DDF compiles', 'table', 'core'),
    ('src/http/http_actor.c', 's_http', 'connections', 'table', 'io'),
    ('src/http/http_actor.c', 's_slots', 'body slots', 'lent', 'io'),
    ('src/http/http_actor.c', 's_storeMemory', 'answer store', 'lent', 'io'),
    ('src/runtime/rt.c', 's_memory', 'queues, messages', 'arena', 'runtime'),
    ('src/app/main.c', 's_atomPool', 'atoms', 'table', 'any'),
    ('src/app/main.c', 's_atomOffsets', 'atoms', 'table', 'any'),
    ('src/app/main.c', 's_atomSlots', 'atoms', 'table', 'any'),
    ('src/app/main.c', 's_ddf', 'DDF index', 'table', 'start-up'),
    ('src/app/main.c', 's_ddfGeneric', 'DDF index', 'table', 'start-up'),
    ('src/app/main.c', 's_ddfScan', 'DDF index', 'table', 'start-up'),
]
WHOLE = ['DDF arena', "SQLite's heap"]          # drawn in the first bar; the rest in the second
OWNERS = [('core', 'core thread'), ('io', 'io thread'), ('runtime', 'every thread'),
          ('any', ''), ('start-up', 'start-up'), ('others', '')]

PATHS = ['CMakeLists.txt', 'src/app/main.c', 'src/store/sql.c', 'src/core/core_actor.c',
         'src/http/http_actor.c', 'src/runtime/rt.c', 'src/device/device.h']
SYMBOLS = ['s_ddfArenaStorage', 's_heap', 's_coreActor', 's_slots', 's_storeMemory', 's_memory',
           's_atomPool', 'DEVICE_SCRATCH_BYTES', 'Arena_Rewind', 'sqlite3_config']


# ------------------------------------------------------------------ the sizes, from the source

def linked():
    """The src/ files the program links: the closure of the deconz target in CMakeLists.txt."""
    with open(os.path.join(figure.ROOT, 'CMakeLists.txt')) as f:
        cm = re.sub(r'#[^\n]*', '', f.read())
    files, links = {}, {}
    for m in re.finditer(r'add_(?:library|executable)\(\s*(\w+)\s+(?:STATIC\s+)?([^)]*)\)', cm):
        files.setdefault(m.group(1), []).extend(m.group(2).split())
    for m in re.finditer(r'target_link_libraries\(\s*(\w+)\s+([^)]*)\)', cm):
        links.setdefault(m.group(1), []).extend(
            w for w in m.group(2).split() if w not in ('PUBLIC', 'PRIVATE', 'INTERFACE')
            and not w.startswith('$'))
    seen, todo = set(), ['deconz']
    while todo:
        t = todo.pop()
        if t not in seen:
            seen.add(t)
            todo.extend(links.get(t, []))
    out = sorted(set(p for t in seen for p in files.get(t, [])
                     if p.startswith('src/') and p.endswith('.c') and 'win32' not in p))
    if not out:
        raise SystemExit('memory-map: no src/ file found linked into the program')
    return out


def includes():
    inc = ['-I' + d for d in sorted(glob.glob(os.path.join(figure.ROOT, 'src', '*')))
           if os.path.isdir(d)]
    for v in ('u_bstream', 'u_sstream', 'u_base64', 'u_threads', 'actor_model', 'cj', 'sqlite3'):
        inc.append('-I' + os.path.join(figure.ROOT, 'vendor', v))
    zb = os.path.join(figure.ROOT, 'vendor', 'phoscon_zbstack', 'src')
    inc += ['-I' + d for d in sorted(set(os.path.dirname(p) for p in
                                         glob.glob(os.path.join(zb, '**', '*.h'), recursive=True)))]
    return inc + ['-I' + zb]


def zerofill(rel, inc):
    """Every zero-filled static of one file and its size in octets, as the compiler lays it out."""
    cc = os.environ.get('CC', 'cc')
    res = subprocess.run([cc, '-std=c99', '-S', '-o', '-', '-DDECONZ_VERSION="0"', '-DDECONZ_DATA_DIR="0"', '-DDC_SIZES_HEADER="dc_sizes_64mb.h"'] + inc +
                         [os.path.join(figure.ROOT, rel)], capture_output=True, text=True)
    if res.returncode != 0:
        raise SystemExit('memory-map: %s does not compile:\n%s' % (rel, res.stderr[:2000]))
    out = {}
    for m in re.finditer(r'\.zerofill\s+__DATA,\w+,_?([\w.]+),(\d+)', res.stdout):   # Mach-O
        out[m.group(1)] = int(m.group(2))
    for m in re.finditer(r'\.l?comm\s+([\w.]+),\s*(\d+)', res.stdout):              # ELF, common
        out[m.group(1)] = int(m.group(2))
    section = ''
    for line in res.stdout.splitlines():                                            # ELF, .bss
        s = line.strip()
        if s.startswith('.bss') or s.startswith('.section\t.bss') or s.startswith('.section .bss'):
            section = 'bss'
        elif s.startswith('.text') or s.startswith('.data') or s.startswith('.section'):
            section = ''
        m = re.match(r'\.size\s+([\w.]+),\s*(\d+)', s)
        if m and section == 'bss':
            out[m.group(1)] = int(m.group(2))
    return out


def sizes():
    """The regions, in octets: each named one, the script scratch split out of the core actor,
    and everything else of src/'s static memory as one."""
    inc = includes()
    files = linked()
    with concurrent.futures.ThreadPoolExecutor(8) as pool:
        found = dict(zip(files, pool.map(lambda r: zerofill(r, inc), files)))
    named = {}
    for rel, sym, region, form, owner in REGIONS:
        if rel not in found or sym not in found[rel]:
            raise SystemExit('memory-map: %s no longer has the static %s' % (rel, sym))
        named[(rel, sym)] = found[rel].pop(sym)
    with open(os.path.join(figure.ROOT, 'src', 'device', 'device.h')) as f:
        m = re.search(r'#define\s+DEVICE_SCRATCH_BYTES\s+\((\d+)\s*\*\s*(\d+)\)', f.read())
    if not m:
        raise SystemExit('memory-map: DEVICE_SCRATCH_BYTES is no longer (a * b) in device.h')
    scratch = int(m.group(1)) * int(m.group(2))
    regions, order = {}, []
    for rel, sym, region, form, owner in REGIONS:
        if region not in regions:
            regions[region] = dict(name=region, form=form, owner=owner, size=0)
            order.append(region)
        regions[region]['size'] += named[(rel, sym)]
    regions['model and devices']['size'] -= scratch
    order.insert(order.index('model and devices') + 1, 'script scratch')
    regions['script scratch'] = dict(name='script scratch', form='arena', owner='core', size=scratch)
    # everything else, by module, the biggest named in its line
    rest = {}
    for rel, syms in found.items():
        mod = rel.split('/')[1]
        rest[mod] = rest.get(mod, 0) + sum(syms.values())
    biggest = [m for m, n in sorted(rest.items(), key=lambda kv: -kv[1]) if n > 0][:3]
    regions['everything else'] = dict(name='everything else', form='table', owner='others',
                                      size=sum(rest.values()),
                                      sub=', '.join(biggest) + ', ...')
    order.append('everything else')
    return [regions[r] for r in order]


# ------------------------------------------------------------------ drawing

def size_text(n):
    if n >= MIB:
        return '%.1f MiB' % (n / MIB)
    return '%d KiB' % round(n / 1024.0)


def seg_rect(f, x, y, w, form):
    kind = FORMS[form][0]
    if kind == 'band':
        f.rect(x, y, w, BAR, 'f-band', rx=0)
        f.rect(x, y, w, BAR, 'f-tag', rx=0)
    else:
        f.rect(x, y, w, BAR, figure.KIND[kind][0], rx=0)


def bar(f, y, regs, total, x0=X0, x1=X1):
    """One bar of regions to its own scale; returns the lowest y it drew at and each one's span."""
    span = {}
    below = []
    x = x0
    for r in regs:
        w = (x1 - x0) * r['size'] / float(total)
        span[r['name']] = (x, x + w)
        seg_rect(f, x, y, w, r['form'])
        sub = r.get('sub') or size_text(r['size'])
        name_w, sub_w = figure.textW(r['name'], 'f-id'), figure.textW(sub, 'f-sub')
        if max(name_w, sub_w) + 20 < w:
            f.fits(r['name'], 'f-id', w - 8, 'the region %s' % r['name'])
            f.fits(sub, 'f-sub', w - 8, 'the region %s' % r['name'])
            if r['form'] == 'heap':
                bw = max(name_w, sub_w) + 16
                f.rect(x + w / 2.0 - bw / 2.0, y + 6, bw, BAR - 12, 'f-blk', rx=1)
            tn = 'f-aid' if r['form'] == 'arena' else 'f-id'
            ts = 'f-asub' if r['form'] == 'arena' else 'f-sub'
            f.text(x + w / 2.0, y + BAR / 2.0 - 2, r['name'], tn, 'middle')
            f.text(x + w / 2.0, y + BAR / 2.0 + 13, sub, ts, 'middle')
        else:
            below.append((x + w / 2.0, r['name'], sub))
        x += w
    # labels that do not fit hang below on a leader. Labels that crowd each other step down,
    # the one whose text runs over the others' leaders deepest, so no leader crosses a label.
    clusters = []
    for item in below:
        if clusters and item[0] - clusters[-1][-1][0] < 170:
            clusters[-1].append(item)
        else:
            clusters.append([item])
    low = y + BAR
    for cl in clusters:
        right = cl[0][0] > (x0 + x1) / 2.0
        anchor = 'end' if right else 'start'
        for i, (cx, name, sub) in enumerate(cl):
            depth = i if right else len(cl) - 1 - i
            ly = y + BAR + 20 + 34 * depth
            f.line([(cx, y + BAR), (cx, ly - 12)], 'f-rule')
            tx = cx + (-S1 if right else S1)
            f.text(tx, ly, name, 'f-lab', anchor)
            f.text(tx, ly + 14, sub, 'f-sub', anchor)
            low = max(low, ly + 18)
    return low, span


S1 = figure.S1


def build():
    regs = sizes()
    total = sum(r['size'] for r in regs)
    whole = [r for r in regs if r['name'] in WHOLE]
    rest = [r for r in regs if r['name'] not in WHOLE]
    rest_total = sum(r['size'] for r in rest)

    f = figure.Fig(W, 700, 'WHERE THE MEMORY GOES',
                   "all of src/'s static memory to scale, each share with one owner; "
                   'the colour is its form')
    y = f.top + 8
    f.text(X0, y + 10, "src/'s static memory", 'f-lab')
    f.text(X0 + figure.textW("src/'s static memory", 'f-lab') + S2, y + 10, size_text(total), 'f-sub')
    y += 22
    first = whole[:1] + [dict(name='the rest', form='gap', owner='', size=rest_total)] + whole[1:]
    low, span = bar(f, y, first, total)
    rx0, rx1 = span['the rest']

    # the second bar hangs from the first's "the rest"
    y2 = low + 110
    f.line([(rx0, y + BAR), (X0, y2 - 40)], 'f-rule')
    f.line([(rx1, y + BAR), (X1, y2 - 40)], 'f-rule')
    mx = ((rx0 + rx1) / 2.0 + (X0 + X1) / 2.0) / 2.0
    f.text(mx, (y + BAR + y2 - 40) / 2.0 + 4, 'the rest, to its own scale', 'f-lab', 'middle')

    # owners over the second bar, a bracket each
    low2, span2 = bar(f, y2, rest, rest_total)
    groups = []
    for key, label in OWNERS:
        names = [r['name'] for r in rest if r['owner'] == key]
        if names and label:
            groups.append((span2[names[0]][0], span2[names[-1]][1], label))
    # the runtime's memory and the atoms are both every thread's: one bracket over both
    ev = [r['name'] for r in rest if r['owner'] in ('runtime', 'any')]
    groups = [g for g in groups if g[2] != 'every thread'] + \
        [(span2[ev[0]][0], span2[ev[-1]][1], 'every thread')]
    for gx0, gx1, label in groups:
        f.hbracket(gx0 + 2, gx1 - 2, y2 - 6, label, cls='f-sub')

    items = [(FORMS[k][0], FORMS[k][1]) for k in ('arena', 'table', 'lent', 'heap')]
    ly = f.legend(low2 + 40, items)
    # the lent swatch keeps the keyline its regions have (the legend draws a band without one)
    cx = MX
    for kind, words in items:
        if kind == 'band':
            f.rect(cx, ly - 9, 18, 12, 'f-tag', rx=1)
        cx += 18 + S2 + figure.textW(words, 'f-sub') + figure.S5
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('memory-map', build, paths=PATHS, symbols=SYMBOLS))
