#!/usr/bin/env python3
"""The device profile's requests p4 sends, who sends each, and the response it reads.

    python3 diagrams/zdp-pairs.py          # images/zdp-pairs.png
Brief: zdp-pairs.brief.md
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import figure  # noqa: E402
from figure import MX, S2, S3, S4  # noqa: E402

W = 1072
XQ, XR, BW, BH = 200, 560, 240, 30

PATHS = ['src/zdp/zdp_spec.h', 'src/zdp/zdp_codec.c', 'src/device/device_interview.c', 'src/device/device_bind.c',
         'src/device/device_neighbors.c', 'src/device/device.c']
SYMBOLS = ['ZDP_RESPONSE', 'ZDP_NODE_DESC_REQ', 'ZDP_ACTIVE_EP_REQ', 'ZDP_SIMPLE_DESC_REQ', 'ZDP_BIND_REQ',
           'ZDP_UNBIND_REQ', 'ZDP_MGMT_BIND_REQ', 'ZDP_MGMT_LQI_REQ', 'ZDP_MGMT_LEAVE_REQ', 'ZDP_NODE_DESC_RSP',
           'ZDP_ACTIVE_EP_RSP', 'ZDP_SIMPLE_DESC_RSP', 'ZDP_MGMT_BIND_RSP', 'ZDP_MGMT_LQI_RSP']

GROUPS = [
    ('the interview', 'what the device is', [
        ('Node_Desc_req', '0x0002', 'Node_Desc_rsp', '0x8002', 'its kind, its manufacturer code'),
        ('Active_EP_req', '0x0005', 'Active_EP_rsp', '0x8005', 'its endpoints'),
        ('Simple_Desc_req', '0x0004', 'Simple_Desc_rsp', '0x8004', 'one endpoint\'s clusters')]),
    ('the binding round', 'the DDF\'s bindings', [
        ('Bind_req', '0x0021', 'Bind_rsp', '0x8021', 'a status'),
        ('Unbind_req', '0x0022', 'Unbind_rsp', '0x8022', 'a status'),
        ('Mgmt_Bind_req', '0x0033', 'Mgmt_Bind_rsp', '0x8033', 'the binding table, a page')]),
    ('the network map', 'who hears whom', [
        ('Mgmt_Lqi_req', '0x0031', 'Mgmt_Lqi_rsp', '0x8031', 'the neighbour table, a page')]),
    ('a delete', 'the device leaves', [
        ('Mgmt_Leave_req', '0x0034', None, None, 'sent once; nothing waits for an answer')]),
]


def build():
    f = figure.Fig(W, 700, 'REQUESTS AND THEIR RESPONSES',
                   'a response\'s cluster is its request\'s with the top bit set, and it repeats the sequence number')
    y = f.top + 10
    f.text(XQ, y, 'p4 sends, to endpoint 0', 'f-lab')
    f.text(XR, y, 'the device answers', 'f-lab')
    f.block(XQ + BW + 14, y - 17, XR - XQ - BW - 28, 26, '| 0x8000', None, 'amb', center=True)
    y += 14
    for name, sub, rows in GROUPS:
        f.group(MX, y + 12, W - 2 * MX, name, sub)
        y += 24
        for q, qc, r, rc, what in rows:
            f.block(XQ, y, BW, BH, q, None, 'blk')
            f.text(XQ + BW - S3, y + BH / 2.0 + 4.5, qc, 'f-num', 'end')
            mid = y + BH / 2.0
            if r:
                f.arrow([(XQ + BW + 1, mid), (XR - 2, mid)], back=True)
                f.block(XR, y, BW, BH, r, None, 'blk')
                f.text(XR + BW - S3, y + BH / 2.0 + 4.5, rc, 'f-num', 'end')
                f.fits(what, 'f-sub', W - MX - XR - BW - S2, 'the note %r' % what)
                f.text(XR + BW + S2, mid + 4, what, 'f-sub')
            else:
                f.text(XQ + BW + S3, mid + 4, what, 'f-sub')
            y += BH + 6
        y += 10

    ly = f.legend(y + 24, [('blk', 'a request or a response'), ('back', 'its response'),
                           ('amb', 'ZDP_RESPONSE, set in every response\'s cluster')])
    f.h = ly + S4
    return f


if __name__ == '__main__':
    sys.exit(figure.main('zdp-pairs', build, paths=PATHS, symbols=SYMBOLS))
