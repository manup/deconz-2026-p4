#!/usr/bin/env python3
"""The network's request table: one all devices share, held while down, freed by each confirm.

    python3 diagrams/aps-table.py          # images/aps-table.png
Brief: aps-table.brief.md
"""

import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
import motion  # noqa: E402
from figure import MX, S4  # noqa: E402

W = 1072
PER_ROW = 16
CW, CH = (W - 2 * MX) / 16.0, 34

PATHS = ['src/zigbee/zigbee_requests.c', 'src/zigbee/zigbee_requests.h', 'src/zigbee/zigbee.c']
SYMBOLS = ['ZIGBEE_REQUESTS_CAPACITY', 'ZIGBEE_REQUESTS_FREE', 'ZIGBEE_REQUESTS_QUEUED', 'ZIGBEE_REQUESTS_SENT', 'ZigbeeRequests_Queue',
           'ZigbeeRequests_NextQueued', 'ZigbeeRequests_Confirm', 'ZIGBEE_CONFIRM_NO_SPACE']


def capacity():
    with open(os.path.join(figure.ROOT, 'src/zigbee/zigbee_requests.h')) as f:
        return int(re.search(r'#define\s+ZIGBEE_REQUESTS_CAPACITY\s+(\d+)', f.read()).group(1))


def table(y, slots):
    """slots: a list of (state, device letter) per slot, state 'free', 'queued' or 'sent'."""
    g = figure.Fig(W, 10)
    for i, (state, dev) in enumerate(slots):
        x = MX + (i % PER_ROW) * CW
        yy = y + (i // PER_ROW) * (CH + 8)
        if state == 'free':
            g.rect(x + 2, yy, CW - 4, CH, 'f-none')
        else:
            g.block(x + 2, yy, CW - 4, CH, dev, None, 'gap' if state == 'queued' else 'blk', center=True)
    return ''.join(g.parts)


def build():
    cap = capacity()
    f = figure.Fig(W, 600, 'THE REQUEST TABLE',
                   'one table of %d that all devices share: held while the network is down, sent while it is up, '
                   'each slot freed by its confirm' % cap)
    yt = f.top + 30
    rows = (cap + PER_ROW - 1) // PER_ROW
    ys = yt + rows * (CH + 8) + 22
    letters = 'ABCDEFGH'
    m = motion.Motion(f, 'aps-table', period=14)

    # the snapshots: (seconds, network, slots taken as (state) in taken order, line)
    def slots(sent, queued):
        out = [('sent', letters[i % 8]) for i in range(sent)]
        out += [('queued', letters[(sent + i) % 8]) for i in range(queued)]
        return out + [('free', '')] * (cap - len(out))

    snaps = [
        (1.5, 'coming up', slots(0, 0), 'the network is coming up; nothing is held'),
        (1.2, 'coming up', slots(0, 5), 'requests are taken and held, queued'),
        (1.2, 'coming up', slots(0, 10), 'still coming up: held, not sent'),
        (1.6, 'up', slots(10, 0), 'up: the queued are sent, oldest first, as the stack has room'),
        (1.2, 'up', slots(6, 0), 'confirms come back by net\'s own tag; each frees its slot'),
        (1.2, 'up', slots(20, 4), 'many devices at once: the table fills'),
        (2.4, 'up', slots(26, 6), 'all %d slots held: the next request is confirmed "no room" at once' % cap),
        (1.4, 'up', slots(18, 2), 'confirms free slots again'),
        (1.6, 'up', slots(4, 0), ''),
    ]
    still = slots(20, 6)
    m.still(table(yt, still))
    m.still(motion.text(MX, ys, 'a snapshot: 20 requests sent and awaiting their confirm, 6 queued for the stack, '
                        '6 slots free', 'f-sub'))
    t = 0.0
    snaps[-1] = (m.period - 0.02 - sum(sn[0] for sn in snaps[:-1]),) + snaps[-1][1:]   # a window may not end at the loop's end
    for dur, net, sl, line in snaps:
        m.at(t, t + dur, table(yt, sl), 0)
        if line:
            m.at(t, t + dur, m.text(MX, ys, line, 'f-sub'), 0)
        if 'no room' in line:
            m.at(t + 0.6, t + dur, '<rect class="f-fail" x="%g" y="%g" width="%g" height="%g" rx="2"/>'
                 % (W - MX - 140, ys + 14, 140, CH) +
                 motion.text(W - MX - 70, ys + 14 + CH / 2.0 + 4, 'no room', 'f-err', 'middle'), 0)
        t += dur

    ly = f.legend(ys + 70, [('blk', 'sent: awaits the stack\'s confirm'), ('gap', 'queued: taken, not yet sent'),
                            ('none', 'free')])
    f.text(MX, ys + 40, 'letters are devices: the table does not know them, so one device can hold many slots',
           'f-sub')
    m.end()
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('aps-table', build, paths=PATHS, symbols=SYMBOLS))
