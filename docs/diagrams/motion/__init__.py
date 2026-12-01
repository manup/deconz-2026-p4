#!/usr/bin/env python3
"""Motion for a figure on the documentation site, and the layout of a state machine.

A figure's still - its PNG, and its SVG wherever motion is unwanted - is complete on its own:
motion only replays, in order, what the still shows at once. What moves is hidden in the still
and shown by rules scoped to the site's `figure.diagram`, under
`prefers-reduced-motion: no-preference`. The renderer's screenshot has no such wrapper, so the
PNG stays byte-identical and its check holds; a reader who asked for less motion, and GitHub's
view of the Markdown, see the still. A pointer resting on a figure pauses it.

A page inlines several figures and their styles are the page's, so every class and keyframe
carries the figure's name. Colours are the design language's variables, never values, so a
figure in motion follows the light or dark theme as its still does.

This package sits in a folder of its own: diagrams/all.py runs every script beside it as a
figure.

    m = motion.Motion(fig, 'alarm-phases', period=26)
    m.at(2.0, 7.6, sm.hot('exit'))          # lit from 2 s to 7.6 s of each loop
    m.travel(pts, 1.6, 2.0)                 # a token along an edge
    m.still(svgText)                        # shown only when nothing moves
    m.end()                                 # the style, last

A state machine is laid out by States, its state lit by hot(), an edge's points returned for a
token; a sequence drawn through Replay is played message by message.
"""

import math

import figure
from figure import S2, esc


def text(x, y, s, cls, anchor='start'):
    """A label as SVG text, for a part that motion shows: it is not added to the figure."""
    a = '' if anchor == 'start' else ' text-anchor="%s"' % anchor
    return '<text class="%s" x="%g" y="%g"%s>%s</text>' % (cls, x, y, a, esc(s))


def rect(x, y, w, h, cls, rx=2):
    return '<rect class="%s" x="%g" y="%g" width="%g" height="%g" rx="%g"/>' % (cls, x, y, w, h, rx)


def path(pts, cls):
    d = 'M%g %g ' % pts[0] + ' '.join('L%g %g' % p for p in pts[1:])
    return '<path class="%s" d="%s"/>' % (cls, d)


class Motion(object):
    """The motion of one figure: parts shown in windows of a loop of `period` seconds."""

    def __init__(self, fig, name, period, fade=0.18):
        self.f, self.period, self.fade = fig, float(period), fade
        self.p = 'mo-' + name
        self.keys = []             # (class, keyframes body)
        self.stills = False

    def pct(self, t):
        return max(0.0, min(100.0, 100.0 * t / self.period))

    def _frames(self, points):
        """Keyframes from (time, declarations) points, held between them."""
        out, last = [], None
        for t, decl in points:
            p = self.pct(t)
            if last is not None and p <= last:
                p = last + 0.001
            p = min(p, 100.0)
            out.append('%.3f%% { %s }' % (p, decl))
            last = p
        return ' '.join(out)

    def _add(self, body, frames):
        cls = '%s-%d' % (self.p, len(self.keys))
        self.keys.append((cls, frames))
        self.f.raw('<g class="%s %s">%s</g>' % (self.p, cls, body))
        return cls

    def text(self, x, y, s, cls, anchor='start', room=None):
        """A label for a part that motion shows, measured as the figure's own are."""
        if room is None:
            room = self.f.w - figure.MX - x
        self.f.fits(s, cls, room, 'the moving label %r' % s)
        return text(x, y, s, cls, anchor)

    def at(self, t0, t1, body, fade=None):
        """body shown from t0 to t1 of each loop; windows is a list of (t0, t1) for several."""
        return self.during([(t0, t1)], body, fade)

    def during(self, windows, body, fade=None):
        k = self.fade if fade is None else fade
        pts = []
        for t0, t1 in windows:
            # a window from the loop's start, or to its end, is shown there without a fade, so
            # that the loop's seam is no flicker
            pts += [(0, 'opacity: 1')] if t0 <= 0 else [(max(t0 - k / 2.0, 0), 'opacity: 0'),
                                                       (t0 + k / 2.0, 'opacity: 1')]
            pts += [(self.period, 'opacity: 1')] if t1 >= self.period else [
                (t1 - k / 2.0, 'opacity: 1'), (min(t1 + k / 2.0, self.period), 'opacity: 0')]
        if pts[0][0] > 0:
            pts.insert(0, (0, 'opacity: 0'))
        if pts[-1][0] < self.period:
            pts.append((self.period, 'opacity: 0'))
        return self._add(body, self._frames(pts))

    def steps(self, t0, dt, bodies, fade=0.0):
        """bodies in turn, each for dt seconds from t0: a countdown, a value changing."""
        for i, b in enumerate(bodies):
            self.at(t0 + i * dt, t0 + (i + 1) * dt, b, fade)

    def travel(self, pts, t0, t1, body=None):
        """A token along the polyline pts from t0 to t1, at an even speed, hidden otherwise."""
        if body is None:
            body = '<circle class="f-now" cx="0" cy="0" r="5.5"/>'
        segs = [math.hypot(b[0] - a[0], b[1] - a[1]) for a, b in zip(pts, pts[1:])]
        total = sum(segs) or 1.0
        k = min(0.08, (t1 - t0) / 4.0)

        def at(p, o):
            return 'opacity: %s; transform: translate(%gpx, %gpx)' % (o, p[0], p[1])

        frames = [(0, at(pts[0], 0)), (max(t0 - k, 0), at(pts[0], 0)), (t0, at(pts[0], 1))]
        run = 0.0
        for p, s in zip(pts[1:], segs):
            run += s
            frames.append((t0 + (t1 - t0) * run / total, at(p, 1)))
        frames += [(t1 + k, at(pts[-1], 0)), (self.period, at(pts[-1], 0))]
        return self._add(body, self._frames(frames))

    def still(self, body):
        """body shown only when nothing moves: in the PNG, and under reduced motion."""
        self.stills = True
        self.f.raw('<g class="%s-still">%s</g>' % (self.p, body))

    def end(self):
        """The figure's style, appended last."""
        p, scope = self.p, 'figure.diagram'
        css = ['.%s { opacity: 0; }' % p,
               '@media (prefers-reduced-motion: no-preference) {',
               '%s .%s { animation-duration: %gs; animation-timing-function: linear; '
               'animation-iteration-count: infinite; animation-fill-mode: both; }'
               % (scope, p, self.period),
               '%s:hover .%s { animation-play-state: paused; }' % (scope, p)]
        if self.stills:
            css.append('%s .%s-still { opacity: 0; }' % (scope, p))
        for cls, _ in self.keys:
            css.append('%s .%s { animation-name: %s; }' % (scope, cls, cls))
        css.append('}')
        for cls, frames in self.keys:
            css.append('@keyframes %s { %s }' % (cls, frames))
        self.f.raw('<style>%s</style>' % '\n'.join(css))


# ---------------------------------------------------------------- a state machine

class States(object):
    """A state machine: states as rounded blocks, transitions as arrows between their sides.

    A state is drawn round-ended so it never reads as a module's block. An edge leaves and enters
    at a side's port, 'n', 's', 'e' or 'w', offset along it, through any points between; its
    points are returned, for a token to travel.
    """

    def __init__(self, fig):
        self.f = fig
        self.s = {}

    def state(self, key, cx, cy, name, sub=None, w=160, h=50, kind='blk'):
        box, tn, ts = figure.KIND[kind]
        self.s[key] = (cx, cy, w, h, name, sub)
        self.f.fits(name, tn, w - 28, 'the state %r' % name)
        if sub:
            self.f.fits(sub, ts, w - 28, 'the state %r' % name)
        self.f.raw(self._shape(key, box, tn, ts))

    def _shape(self, key, box, tn, ts):
        cx, cy, w, h, name, sub = self.s[key]
        out = [rect(cx - w / 2.0, cy - h / 2.0, w, h, box, rx=h / 2.0)]
        if sub:
            out += [text(cx, cy - 3, name, tn, 'middle'), text(cx, cy + 13, sub, ts, 'middle')]
        else:
            out.append(text(cx, cy + 4.5, name, tn, 'middle'))
        return ''.join(out)

    def hot(self, key):
        """The state lit: what motion shows while the machine is in it."""
        return self._shape(key, 'f-now', 'f-aid', 'f-asub')

    def port(self, key, side, off=0):
        cx, cy, w, h = self.s[key][:4]
        return {'n': (cx + off, cy - h / 2.0), 's': (cx + off, cy + h / 2.0),
                'e': (cx + w / 2.0, cy + off), 'w': (cx - w / 2.0, cy + off)}[side]

    def edge(self, a, b, out, into, via=(), label=None, sub=None, at=None, anchor='start',
             room=220, back=False, off=(0, 0)):
        """A transition from a's side `out` to b's side `into`; its label at `at`, or beside the
        first segment's middle."""
        pts = [self.port(a, out, off[0])] + list(via) + [self.port(b, into, off[1])]
        self.f.line(pts, 'f-back' if back else 'f-out', 'line' if back else 'ink')
        if label:
            if at is None:
                (x0, y0), (x1, y1) = pts[0], pts[1]
                at = ((x0 + x1) / 2.0 + (S2 if y0 != y1 else 0), (y0 + y1) / 2.0 - (6 if y0 == y1 else 0))
                anchor = 'middle' if y0 == y1 else 'start'
            self.f.fits(label, 'f-msg', room, 'the edge %r' % label)
            self.f.text(at[0], at[1], label, 'f-msg', anchor)
            if sub:
                self.f.fits(sub, 'f-sub', room, 'the edge %r' % label)
                self.f.text(at[0], at[1] + 14, sub, 'f-sub', anchor)
        return pts

    def start(self, key, side='w', length=34):
        """The initial state's mark: a dot and an arrow into it."""
        x, y = self.port(key, side)
        dx, dy = {'w': (-length, 0), 'e': (length, 0), 'n': (0, -length), 's': (0, length)}[side]
        self.f.raw('<circle class="k-ink" cx="%g" cy="%g" r="5"/>' % (x + dx, y + dy))
        self.f.line([(x + dx, y + dy), (x, y)], 'f-out', 'ink')


def hotEdge(pts):
    """An edge lit while a token travels it: a wide amber stroke under the token."""
    d = 'M%g %g ' % pts[0] + ' '.join('L%g %g' % p for p in pts[1:])
    return '<path d="%s" style="fill: none; stroke: var(--amber); stroke-width: 3"/>' % d


# ---------------------------------------------------------------- a sequence played

class Replay(object):
    """A sequence played: each message lit in turn, a token running along its arrow.

    It stands in for a figure.Seq while the figure is drawn: msg and self_msg draw as the Seq does
    and keep each arrow's points; the rest is the Seq's. play() then lights them in order.
    """

    def __init__(self, seq):
        self.seq = seq
        self.arrows = []
        self.marks = {}            # an arrow's order: its amber mark, shown once it has arrived

    def __getattr__(self, name):
        return getattr(self.seq, name)

    def msg(self, a, b, name, sub=None, **kw):
        n = len(self.seq.f.parts)
        y = self.seq.msg(a, b, name, sub, **kw)
        if kw.get('amber'):
            self.marks[len(self.arrows)] = [p for p in self.seq.f.parts[n:] if 'class="f-now"' in p][0]
        xa, xb = self.seq.x[a], self.seq.x[b]
        k = 2 if xb > xa else -2
        self.arrows.append([(xa + k, y), (xb - k, y)])
        return y

    def self_msg(self, a, name, sub=None, side='right'):
        y = self.seq.self_msg(a, name, sub, side)
        x = self.seq.x[a]
        k, e = (28, 2) if side == 'right' else (-28, -2)
        self.arrows.append([(x + e, y), (x + k, y), (x + k, y + 14), (x + e, y + 14)])
        return y

    def play(self, m, t0=0.6, step=1.1, run=0.45, only=None):
        """Each message from t0, `step` seconds apart, lit while it is the one under way, a token
        along it; `only` picks the arrows by their order. Returns the time the last token arrives."""
        order = list(range(len(self.arrows))) if only is None else list(only)
        parts = self.seq.f.parts
        t = t0
        for i in order:
            pts = self.arrows[i]
            m.at(t, t + step, hotEdge(pts))
            m.travel(pts, t, t + run)
            if i in self.marks:
                # the still's mark of what is waited for, shown in motion once its message arrived
                parts[parts.index(self.marks[i])] = '<g class="%s-still">%s</g>' % (m.p, self.marks[i])
                m.stills = True
                m.at(t + run, m.period, self.marks[i])
            t += step
        if t - step + run > m.period - 0.6:
            raise SystemExit('motion: %d messages need %.1f s, the loop is %.1f s'
                             % (len(order), t - step + run + 0.6, m.period))
        return t - step + run
