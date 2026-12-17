#!/usr/bin/env python3
"""The modules as the build links them: one library each, each linking only those below.

Content only: the style and the renderer are figure.py's. Brief: layers.brief.md.
A row only links rows below it (CMakeLists.txt); a vendored library sits beside the row of
the module that links it.

    python3 diagrams/layers.py          # images/layers.png
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import D, MX, S2, S4, S5  # noqa: E402

W = 1100
BH, BG = 44, 8
X0, X1 = 80, 740               # the src/ modules
V0, V1 = 768, W - MX           # the vendored libraries
RULE = 56                      # the platform line: the air, the rule with its chips, the air

# Each row: the src/ modules in it, then the vendored libraries its modules link.
ROWS = [
    ([('app', 'the process: its options, its setup, the supervisor')], []),
    ([('rest', 'the REST API'), ('webapp', 'the web app\'s page and stats')], []),
    ([('core', 'the model and the behaviours, and their actor')], []),
    ([('api_write', 'deCONZ v2\'s writes: a client\'s, a rule\'s, a schedule\'s')], []),
    ([('api_state', 'what the API reads: the object a path names')], []),
    ([('device', 'what devices do: interview, bind, read, ask'), ('zdp_mgmt_lqi', 'neighbour tables')], []),
    ([('api_path', 'deCONZ v2\'s API paths: what a path names for a method')], []),
    ([('apsde', 'APS data requests: one send, each confirm to its owner')], []),
    ([('model', 'what devices are, and what is kept of them'), ('discovery', 'SSDP and description.xml')], []),
    ([('zigbee', 'one Zigbee network'), ('ddf', 'device descriptions'), ('zcl', 'ZCL frames'),
      ('zdp', 'ZDP frames')],
     [('phoscon_zbstack', 'the Zigbee stack'), ('cj', 'JSON reader')]),
    ([('store', 'the database'), ('http', 'HTTP and WebSockets'), ('js', 'the DDFs\' JavaScript')],
     [('sqlite3', None)]),
    ([('runtime', 'actors, threads, timers'), ('json', 'JSON out'), ('crypto', 'scrypt, an alarm code\'s hash')],
     [('actor_model', 'the actor service')]),
    ([('log', 'the process log'), ('graphics', 'graphic files: checked, a library'),
      ('openssl', 'OpenSSL, opened at run time')], []),
]
PLATFORM = [('pl_posix', 'Linux %s macOS %s the BSDs' % (D, D), 'blk'),
            ('pl_win32', 'Windows: a stub', 'owe')]
BASE = ('base', 'text, atoms, arenas, digests')
VENDOR_PLATFORM = ('u_threads', 'pthreads %s Win32' % D)
VENDOR_BASE = ('u_bstream %s u_sstream' % D, 'u_base64 too')

# a module that shares its protocol's directory, as the layer audit's SHARED_DIRS
SHARED = {'zdp_mgmt_lqi': 'src/zdp/zdp_mgmt_lqi.c'}
PATHS = ([SHARED.get(n, 'src/%s' % n) for row in ROWS for n, _s in row[0]] +
         ['src/platform/pl_posix.c', 'src/platform/pl_net_posix.c', 'src/platform/pl_win32.c',
          'src/platform/pl_net_win32.c', 'src/platform/pl.h', 'src/platform/pl_net.h', 'src/base',
          'vendor/phoscon_zbstack', 'vendor/cj', 'vendor/sqlite3', 'vendor/actor_model',
          'vendor/u_threads/u_threads_pthreads.c', 'vendor/u_threads/u_threads_win32.c',
          'vendor/u_bstream', 'vendor/u_sstream', 'vendor/u_base64'])


def row(f, y, blocks, x0, x1, kind='blk'):
    n = len(blocks)
    w = (x1 - x0 - (n - 1) * S2) / float(n)
    for j, b in enumerate(blocks):
        f.block(x0 + j * (w + S2), y, w, BH, b[0], b[1], b[2] if len(b) > 2 else kind)


def build():
    f = figure.Fig(W, 1000, 'MODULES: ONE LIBRARY EACH, LINKED DOWNWARDS',
                   'a module links only the rows below it; the platform layer alone touches the system')
    top = y = f.top + S5
    f.text(X0, y - S2, 'src/', 'f-lab')
    f.text(V0, y - S2, 'vendor/', 'f-lab')
    for mods, vendor in ROWS:
        row(f, y, mods, X0, X1)
        if vendor:
            row(f, y, vendor, V0, V1, 'keep')
        y += BH + BG
    y -= BG

    # the platform line: src/ above it reaches the system only through these two headers;
    # the vendored libraries make their own system calls, so the line stops at src/
    mid = y + RULE / 2.0
    x = X0
    for c in ('pl.h', 'pl_net.h'):
        x += f.chip(x, mid - 12, c) + figure.S1
    f.line([(x + figure.S1, mid), (X1, mid)], 'f-out')
    f.text(X1, mid - S2, 'src/ above reaches the system and the C library only through these',
           'f-sub', 'end')
    y += RULE

    row(f, y, PLATFORM, X0, X1)
    row(f, y, [VENDOR_PLATFORM], V0, V1, 'keep')
    y += BH + BG
    row(f, y, [BASE], X0, X1)
    row(f, y, [VENDOR_BASE], V0, V1, 'keep')
    bottom = y + BH

    # the one arrow: links go down
    ax = MX + 14
    f.line([(ax, top), (ax, bottom)], 'f-out', 'ink')
    f.text(ax - 4, (top + bottom) / 2.0, 'EACH LINKS ONLY WHAT IS BELOW', 'f-cap', 'middle', rotate=-90)

    ly = f.legend(bottom + 36, [('blk', 'a module of src/, one library'),
                                ('keep', 'vendored, compiled as it is'),
                                ('owe', 'a stub'), ('tag', 'the platform\'s interface')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('layers', build, paths=PATHS))
