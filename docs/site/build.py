#!/usr/bin/env python3
# SPDX-License-Identifier: BSD-3-Clause
# Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh
"""Builds a project's docs/ folder into a static HTML site.

Python's standard library only, so the same command runs on a laptop and in CI:

    python3 docs/site/build.py docs                       # writes _site/ beside docs/
    python3 docs/site/build.py docs --out /tmp/site --title "deCONZ p4"
    python3 docs/site/build.py docs --repo https://github.com/org/project/blob/main/
    python3 docs/site/build.py docs --strict              # fails on a dangling link or image
    python3 docs/site/build.py docs --public --repo URL   # the published site, without internal/

Open _site/index.html in a browser; no server is needed.

Every .md file becomes a page at the same path. Each folder is a group in the sidebar, the
top-level files first and a folder named internal last; a page in modules/ is listed by its file
name, the module's name. index.md or README.md at the top is the landing page; without one, the
landing page opens with architecture.md's first paragraph and its figure of the modules, then
lists every page. Folders named diagrams or site, and anything starting with _ or ., are not
published.

A figure the renderer wrote as images/x.png with images/x.svg beside it is put into the page as
that SVG, so it follows the light or dark theme, and a module's name in it links to the module's
page. Links to .md files point to their pages; with
--repo, a link out of docs/ points to the file in the repository. A link or image whose file
doesn't exist is reported; with --strict the build then fails, so CI can run it as a check.
--public leaves internal/ out of the site: a link into it points to the repository, as a link
out of docs/ does, and without --repo it is reported like a dangling link.

A file a page links to or shows is copied beside the page. So is a src, or a <link>'s href, in a
raw HTML block. One out of docs/, such as a script of the project's own, is copied under _repo/ at
its path in the repository, with the modules it imports by a relative static import.

The Markdown is the subset the guides use: headings, paragraphs, lists, tables, fenced code,
block quotes, rules, images, links, code spans, bold and italics.
"""

import html
import os
import re
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
SKIP_DIRS = ('diagrams', 'site')
LAST_GROUP = 'internal'
CODE_GROUPS = ('modules',)          # pages named after code: listed by file name, linked from figures
REPO_DIR = '_repo'                  # where files from out of docs/ go, at their path in the repository
IMPORT = re.compile(r'''(?:\bfrom|\bimport)\s*\(?\s*['"](\.{1,2}/[^'"]+)['"]''')   # a relative module
API_GROUPS = ('api',)               # API docs: each call drawn as a unit, see api_calls()
GROUP_NAMES = {'api': 'API'}        # a folder whose heading isn't its name capitalized
LINKABLE = re.compile(r'(?:<rect class="f-[a-z]+"[^>]*/>\n)?<text class="f-(?:id|aid|bid)"[^>]*>([^<]+)</text>'
                      r'(?:\n<text class="f-(?:sub|asub|bsub)"[^>]*>[^<]*</text>)?')   # a block: box, name, line


# ------------------------------------------------------------------ inline

def esc(s):
    return html.escape(s, quote=False)


def attr(s):
    return html.escape(s, quote=True)


class Inline(object):
    """Turns one paragraph's text into HTML; links are resolved by the page."""

    def __init__(self, page):
        self.page = page

    def __call__(self, text):
        held = []

        def hold(s):
            held.append(s)
            return '\x00%d\x00' % (len(held) - 1)

        text = re.sub(r'(`+)(.+?)(?<!`)\1(?!`)',
                      lambda m: hold('<code>%s</code>' % esc(m.group(2).strip())), text)
        text = re.sub(r'<(https?://[^>\s]+)>',
                      lambda m: hold('<a href="%s">%s</a>' % (attr(m.group(1)), esc(m.group(1)))), text)
        text = re.sub(r'\\([\\`*_{}\[\]()#+\-.!|<>~])', lambda m: hold(esc(m.group(1))), text)
        text = esc(text)
        text = re.sub(r'!\[([^\]]*)\]\(([^)\s]+)(?:\s+&quot;[^&]*&quot;)?\)',
                      lambda m: hold('<img src="%s" alt="%s">'
                                     % (attr(self.page.asset(m.group(2))), attr(html.unescape(m.group(1))))),
                      text)
        text = re.sub(r'\[([^\]]+)\]\(([^)\s]+)\)',
                      lambda m: hold('<a href="%s">%s</a>' % (attr(self.page.link(html.unescape(m.group(2)))),
                                                               self.emphasis(m.group(1)))), text)
        text = self.emphasis(text)
        text = re.sub(r'(?: {2,}|\\)\n', '<br>\n', text)
        while '\x00' in text:
            text = re.sub(r'\x00(\d+)\x00', lambda m: held[int(m.group(1))], text)
        return text

    @staticmethod
    def emphasis(text):
        text = re.sub(r'\*\*(?=\S)(.+?)(?<=\S)\*\*', r'<strong>\1</strong>', text, flags=re.S)
        text = re.sub(r'(?<![A-Za-z0-9])__(?=\S)(.+?)(?<=\S)__(?![A-Za-z0-9])', r'<strong>\1</strong>', text, flags=re.S)
        text = re.sub(r'(?<![*\w])\*(?=[^\s*])(.+?)(?<=[^\s*])\*(?![*\w])', r'<em>\1</em>', text, flags=re.S)
        text = re.sub(r'(?<![A-Za-z0-9_])_(?=\S)(.+?)(?<=\S)_(?![A-Za-z0-9_])', r'<em>\1</em>', text, flags=re.S)
        text = re.sub(r'~~(?=\S)(.+?)(?<=\S)~~', r'<del>\1</del>', text, flags=re.S)
        return text


# ------------------------------------------------------------------- blocks

FENCE = re.compile(r'^(\s*)(`{3,}|~{3,})\s*([\w+-]*)')
HEADING = re.compile(r'^(#{1,6})\s+(.*?)\s*#*\s*$')
RULE = re.compile(r'^\s{0,3}([-*_])(\s*\1){2,}\s*$')
ITEM = re.compile(r'^(\s*)([-*+]|\d{1,9}[.)])(\s+|$)')
QUOTE = re.compile(r'^\s{0,3}>\s?')
SEPARATOR = re.compile(r'^\s*\|?\s*:?-+:?\s*(\|\s*:?-+:?\s*)*\|?\s*$')
FIGURE = re.compile(r'^\s*!\[([^\]]*)\]\(([^)\s]+)(?:\s+"[^"]*")?\)\s*$')
HTML_BLOCK = re.compile(r'^\s{0,3}<(/?[a-zA-Z][\w-]*|!--)')


def indent(line):
    return len(line) - len(line.lstrip(' '))


def cells(line):
    """A table row's cells: split on | outside code spans, an escaped \\| kept."""
    line = line.strip()
    if line.startswith('|'):
        line = line[1:]
    if line.endswith('|') and not line.endswith('\\|'):
        line = line[:-1]
    out, cur, code, i = [], '', False, 0
    while i < len(line):
        c = line[i]
        if c == '\\' and i + 1 < len(line) and line[i + 1] == '|':
            cur += '|'
            i += 2
            continue
        if c == '`':
            code = not code
        if c == '|' and not code:
            out.append(cur.strip())
            cur = ''
        else:
            cur += c
        i += 1
    out.append(cur.strip())
    return out


class Blocks(object):
    """Turns a page's lines into HTML, block by block."""

    def __init__(self, page):
        self.page = page
        self.inline = Inline(page)

    def starts_block(self, lines, i):
        line = lines[i]
        return bool(FENCE.match(line) or HEADING.match(line) or RULE.match(line) or QUOTE.match(line)
                    or ITEM.match(line) or (i + 1 < len(lines) and '|' in line and SEPARATOR.match(lines[i + 1])))

    def render(self, lines, tight=False):
        out, i = [], 0
        while i < len(lines):
            line = lines[i]
            if not line.strip():
                i += 1
                continue
            m = FENCE.match(line)
            if m:
                i = self.fence(lines, i, m, out)
                continue
            m = HEADING.match(line)
            if m:
                out.append(self.page.heading(len(m.group(1)), m.group(2), self.inline))
                i += 1
                continue
            if RULE.match(line):
                out.append('<hr>')
                i += 1
                continue
            if i + 1 < len(lines) and '|' in line and SEPARATOR.match(lines[i + 1]):
                i = self.table(lines, i, out)
                continue
            if QUOTE.match(line):
                j = i
                while j < len(lines) and lines[j].strip() and (QUOTE.match(lines[j]) or j > i):
                    j += 1
                inner = [QUOTE.sub('', l, count=1) for l in lines[i:j]]
                out.append('<blockquote>\n%s\n</blockquote>' % self.render(inner))
                i = j
                continue
            m = ITEM.match(line)
            if m:
                i = self.list(lines, i, out)
                continue
            m = FIGURE.match(line)
            if m:
                out.append(self.page.figure(html.unescape(m.group(1)), m.group(2)))
                i += 1
                continue
            if HTML_BLOCK.match(line):
                j = i
                while j < len(lines) and lines[j].strip():
                    j += 1
                out.append(self.page.raw('\n'.join(lines[i:j])))
                i = j
                continue
            j = i + 1
            while j < len(lines) and lines[j].strip() and not self.starts_block(lines, j):
                j += 1
            text = self.inline('\n'.join(l.strip() for l in lines[i:j]))
            out.append(text if tight else '<p>%s</p>' % text)
            i = j
        return '\n'.join(out)

    def fence(self, lines, i, m, out):
        mark, lang = m.group(2), m.group(3)
        body, j = [], i + 1
        while j < len(lines) and not lines[j].strip().startswith(mark[0] * len(mark)):
            body.append(lines[j][min(indent(lines[j]), len(m.group(1))):])
            j += 1
        cls = ' class="language-%s"' % attr(lang) if lang else ''
        out.append('<pre><code%s>%s</code></pre>' % (cls, highlight(lang, '\n'.join(body))))
        return j + 1

    def table(self, lines, i, out):
        head = cells(lines[i])
        align = []
        for c in cells(lines[i + 1]):
            left, right = c.startswith(':'), c.endswith(':')
            side = 'center' if left and right else 'right' if right else 'left' if left else ''
            align.append(' style="text-align:%s"' % side if side else '')
        j, rows = i + 2, []
        while j < len(lines) and lines[j].strip() and '|' in lines[j]:
            rows.append(cells(lines[j]))
            j += 1

        def row(cs, tag):
            cs = (cs + [''] * len(head))[:len(head)]
            return '<tr>%s</tr>' % ''.join('<%s%s>%s</%s>' % (tag, align[k] if k < len(align) else '',
                                                              self.inline(c), tag) for k, c in enumerate(cs))
        out.append('<div class="table"><table>\n<thead>%s</thead>\n<tbody>\n%s\n</tbody>\n</table></div>'
                   % (row(head, 'th'), '\n'.join(row(r, 'td') for r in rows)))
        return j

    def list(self, lines, i, out):
        first = ITEM.match(lines[i])
        base = len(first.group(1))
        ordered = first.group(2)[0].isdigit()
        items, loose, j = [], False, i
        while j < len(lines):
            m = ITEM.match(lines[j])
            if not m or len(m.group(1)) != base or m.group(2)[0].isdigit() != ordered:
                break
            width = len(m.group(1)) + len(m.group(2)) + max(1, len(m.group(3)))
            body = [lines[j][len(m.group(0)):]]
            j += 1
            while j < len(lines):
                line = lines[j]
                if not line.strip():
                    k = j
                    while k < len(lines) and not lines[k].strip():
                        k += 1
                    if k < len(lines) and indent(lines[k]) > base:
                        body.extend([''] * (k - j))
                        j = k
                        continue
                    nxt = ITEM.match(lines[k]) if k < len(lines) else None
                    if nxt and len(nxt.group(1)) == base and nxt.group(2)[0].isdigit() == ordered:
                        loose = True
                        j = k
                    break
                if indent(line) > base:
                    body.append(line[min(indent(line), width):])
                elif ITEM.match(line) or self.starts_block(lines, j) or not body[-1].strip():
                    break
                else:
                    body.append(line)               # a lazy continuation of the item's text
                j += 1
            if any(not b.strip() for b in body[1:-1]):
                loose = True
            items.append(body)
        tag = 'ol' if ordered else 'ul'
        start = int(first.group(2)[:-1]) if ordered else 1
        opening = '<ol start="%d">' % start if ordered and start != 1 else '<%s>' % tag
        out.append('%s\n%s\n</%s>' % (opening, '\n'.join('<li>%s</li>' % self.render(b, tight=not loose)
                                                         for b in items), tag))
        return j



# ---------------------------------------------------------------- code

JSON_TOKEN = re.compile(r'("(?:[^"\\]|\\.)*")(\s*:)?|(-?\d+(?:\.\d+)?(?:[eE][+-]?\d+)?)|\b(true|false|null)\b'
                        r'|([{}\[\],:]|…)')


def highlight_json(text):
    def token(m):
        if m.group(1):
            kind = 'key' if m.group(2) else 'str'
            return '<span class="tk-%s">%s</span>%s' % (kind, esc(m.group(1)), esc(m.group(2) or ''))
        if m.group(3):
            return '<span class="tk-num">%s</span>' % m.group(3)
        if m.group(4):
            return '<span class="tk-lit">%s</span>' % m.group(4)
        return '<span class="tk-pun">%s</span>' % esc(m.group(5))
    out, last = [], 0
    for m in JSON_TOKEN.finditer(text):
        out.append(esc(text[last:m.start()]))
        out.append(token(m))
        last = m.end()
    out.append(esc(text[last:]))
    return ''.join(out)


def highlight_http(text):
    """A request or an answer: its first line, its fields, then a JSON body if it has one."""
    head, sep, body = text.partition('\n\n')
    lines = head.split('\n')
    m = re.match(r'(%s) (\S+)(.*)$' % METHODS, lines[0])
    out = [('<span class="tk-verb">%s</span> <span class="tk-path">%s</span><span class="tk-pun">%s</span>'
            % (m.group(1), esc(m.group(2)), esc(m.group(3)))) if m else esc(lines[0])]
    for line in lines[1:]:
        name, colon, value = line.partition(':')
        out.append('<span class="tk-hdr">%s%s</span>%s' % (esc(name), colon, esc(value)) if colon else esc(line))
    return '\n'.join(out) + (sep + highlight_json(body) if sep else '')


def highlight(lang, text):
    if lang == 'json':
        return highlight_json(text)
    if lang == 'http':
        return highlight_http(text)
    return esc(text)


# ----------------------------------------------------------------- api

METHODS = 'GET|POST|PUT|PATCH|DELETE|HEAD|OPTIONS'
API_LABELS = 'Parameters|Example|Examples|Fields|Errors|Request|Response'


def method(name):
    return '<span class="method m-%s">%s</span>' % (name.lower(), name)


def api_path(path):
    """A path with its placeholders, such as <apikey>, set apart."""
    return re.sub(r'&lt;([^&]+?)&gt;', r'<var>&lt;\1&gt;</var>', path)


def exchange(m):
    """An example's request and answer as one panel; a <details> right after it, such as the
    whole of a shortened answer, opens at the panel's foot."""
    more = ('<details class="more"><summary>%s</summary>%s</details>' % (m.group(3), m.group(4))
            if m.group(3) else '')
    return ('<div class="exchange"><div class="cap">Request</div>%s<div class="cap">Response</div>%s%s</div>'
            % (m.group(1), m.group(2), more))


def api_calls(body):
    """An API doc's body with each call drawn as a unit, as guides/api.md writes them: the
    heading of a call followed by its method and path as code, its origin as a tag beside the
    heading, its parts' bold labels as labels, and an example's request and answer as one panel
    (see exchange()).
    Under the heading "Calls" comes a list of every call. The Markdown stays plain, so it reads
    the same on GitHub."""
    calls = []

    def part(chunk):
        m = re.match(r'(<h([23]) id="([^"]+)">)(.*?)(<a class="anchor".*?</h\2>)', chunk, re.S)
        if not m:
            return chunk
        head_open, level, hid, title, head_close = m.groups()
        rest = chunk[m.end():]
        tag = ''
        o = re.search(r'<p><strong>Origin</strong>: (\w+)\.?\s*(.*?)</p>\n?', rest, re.S)
        if o:
            tag = '<span class="tag tag-%s">%s</span>' % (attr(o.group(1).lower()), esc(o.group(1)))
            more = o.group(2).strip()
            rest = rest[:o.start()] + ('<p>%s</p>\n' % more if more else '') + rest[o.end():]
        e = re.match(r'\s*<p><code>(%s) ([^<]+)</code></p>' % METHODS, rest)
        if e:
            rest = '\n<div class="endpoint">%s<code>%s</code></div>%s' % (
                method(e.group(1)), api_path(e.group(2)), rest[e.end():])
            calls.append((hid, title, e.group(1), e.group(2), tag))
        rest = re.sub(r'<p><strong>(%s)</strong>(?::\s*(.*?))?</p>' % API_LABELS,
                      lambda l: '<h4 class="label">%s</h4>' % l.group(1)
                      + ('<p>%s</p>' % (l.group(2)[:1].upper() + l.group(2)[1:]) if l.group(2) else ''),
                      rest, flags=re.S)
        rest = re.sub(r'(<pre><code class="language-http">.*?</pre>)\s*(<pre><code class="language-json">.*?</pre>)'
                      r'(?:\s*<details>\s*<summary>(.*?)</summary>\s*(<pre>.*?</pre>)\s*</details>)?', exchange, rest, flags=re.S)
        chunk = head_open + title + tag + head_close + rest
        return '<section class="call">\n%s\n</section>' % chunk if level == '3' and e else chunk

    parts = [part(c) for c in re.split(r'(?=<h[23] id=)', body)]
    if calls:
        rows = ''.join('<a href="#%s">%s<code>%s</code><span class="name">%s%s</span></a>'
                       % (hid, method(verb), api_path(path), title, tag) for hid, title, verb, path, tag in calls)
        for k, c in enumerate(parts):
            if c.startswith('<h2 id="calls">'):
                h = c.index('</h2>') + 5
                parts[k] = c[:h] + '\n<nav class="calls" aria-label="Calls">%s</nav>' % rows + c[h:]
    return ''.join(parts)


# -------------------------------------------------------------------- pages

def group_name(g):
    return GROUP_NAMES.get(g, g.replace('-', ' ').capitalize())


def slug(text):
    s = re.sub(r'<[^>]+>', '', text).lower()
    s = re.sub(r'[^\w\s-]', '', s, flags=re.UNICODE).strip()
    return re.sub(r'[\s]+', '-', s) or 'section'


def plain(md):
    """A heading's or a lead's text without its Markdown."""
    s = re.sub(r'!\[[^\]]*\]\([^)]*\)', '', md)
    s = re.sub(r'\[([^\]]+)\]\([^)]*\)', r'\1', s)
    return re.sub(r'[`*_]', '', s).strip()


class Page(object):
    def __init__(self, site, src):
        self.site = site
        self.src = src                                      # relative to docs/, with / separators
        name = os.path.splitext(src)[0]
        if src in ('index.md', 'README.md'):
            name = 'index'
        self.out = name + '.html'
        self.depth = self.out.count('/')
        self.stem = os.path.basename(name)
        self.group = src.split('/', 1)[0] if '/' in src else ''
        self.code = self.group in CODE_GROUPS
        with open(os.path.join(site.docs, src), encoding='utf-8') as f:
            self.text = f.read().replace('\r\n', '\n')
        m = re.search(r'^#\s+(.+?)\s*#*\s*$', self.text, re.M)
        self.title = plain(m.group(1)) if m else os.path.basename(name)
        self.intro = self.lead = ''
        for para in re.split(r'\n\s*\n', self.text):
            p = para.strip()
            if p and not re.match(r'(#|!\[|```|\||[-*+] |\d+\. |<|>)', p):
                self.intro = ' '.join(p.split())
                self.lead = re.split(r'(?<=[.!?])\s', plain(self.intro), maxsplit=1)[0]
                break
        self.label = self.stem if self.code else self.title
        self.ids = set()

    def root(self):
        return '../' * self.depth

    def resolve(self, target):
        """A link's target as a path relative to docs/, or None for a URL or an anchor."""
        if re.match(r'^[a-z][a-z0-9+.-]*:|^#|^/', target):
            return None
        path = target.split('#', 1)[0]
        return os.path.normpath(os.path.join(os.path.dirname(self.src), path)).replace(os.sep, '/')

    def hidden(self, rel):
        return self.site.hidden(rel)

    def check(self, rel, target):
        """Notes a link or image whose file doesn't exist, or a .md that isn't published."""
        if rel is None:
            return
        exists = os.path.exists(os.path.join(self.site.docs, rel))
        if os.path.normpath(os.path.join('docs', rel)).startswith('..'):
            bad = True                                      # out of the repository
        elif self.hidden(rel):
            bad = not self.site.repo or not exists
        else:
            bad = not exists or rel.endswith('.md') and not rel.startswith('../') and rel not in self.site.by_src
        if bad:
            self.site.dangling.add((self.src, target))

    def link(self, target):
        rel = self.resolve(target)
        self.check(rel, target)
        if rel is None:
            return target
        anchor = '#' + target.split('#', 1)[1] if '#' in target else ''
        if rel.startswith('../') or self.hidden(rel):
            if self.site.repo:
                return self.site.repo + os.path.normpath(os.path.join('docs', rel)).replace(os.sep, '/') + anchor
            return target
        if rel.endswith('.md'):
            page = self.site.by_src.get(rel)
            if page:
                return self.root() + page.out + anchor
        else:
            self.site.assets.add(rel)                       # a file linked for download
        return target

    def asset(self, target):
        """A file the page shows or runs. One in docs/ is copied to the same place; one out of
        docs/ is copied under _repo/ at its path in the repository, and the target points there."""
        rel = self.resolve(target)
        self.check(rel, target)
        if rel is None or (self.src, target) in self.site.dangling:
            return target
        src = os.path.normpath(os.path.join(self.site.docs, rel))
        if self.hidden(rel) or not os.path.isfile(src):     # left out: no copy, and not a repo link
            self.site.dangling.add((self.src, target))
            return target
        if rel.startswith('../'):
            path = self.site.outside(src)
            return self.root() + path + ('#' + target.split('#', 1)[1] if '#' in target else '')
        self.site.assets.add(rel)
        return target

    def raw(self, block):
        """A raw HTML block, its src and href resolved: a src, or a <link>'s href, like an image,
        and any other href like a Markdown link."""
        def one(tag, m):
            value = html.unescape(m.group(2))
            value = self.asset(value) if m.group(1) == 'src' or tag == 'link' else self.link(value)
            return '%s="%s"' % (m.group(1), attr(value))
        return re.sub(r'<([a-zA-Z][\w-]*)\b[^>]*>',
                      lambda t: re.sub(r'\b(src|href)="([^"]*)"', lambda m: one(t.group(1).lower(), m),
                                       t.group(0)), block)

    def figure(self, alt, target):
        rel = self.resolve(target)
        self.check(rel, target)
        if rel and rel.endswith('.png') and not self.hidden(rel):
            vector = os.path.join(self.site.docs, rel[:-4] + '.svg')
            if os.path.exists(vector):
                with open(vector, encoding='utf-8') as f:
                    svg = f.read()
                svg = svg.replace('<svg ', '<svg role="img" aria-label="%s" ' % attr(alt), 1)
                return '<figure class="diagram">%s</figure>' % self.site.linkify(svg, self.root(), self)
        return '<figure><img src="%s" alt="%s" loading="lazy"></figure>' % (attr(self.asset(target)), attr(alt))

    def heading(self, level, md, inline):
        text = inline(md)
        base = hid = slug(text)
        n = 1
        while hid in self.ids:
            n += 1
            hid = '%s-%d' % (base, n)
        self.ids.add(hid)
        if level == 1:
            return '<h1 id="%s">%s</h1>' % (hid, text)
        return ('<h%d id="%s">%s<a class="anchor" href="#%s" aria-label="Link to this section">%s</a></h%d>'
                % (level, hid, text, hid, LINK_ICON, level))

    def body(self):
        body = Blocks(self).render(self.text.split('\n'))
        return api_calls(body) if self.group in API_GROUPS else body


# --------------------------------------------------------------------- site

LINK_ICON = ('<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M10 14a4.5 4.5 0 0 0 6.4 0l3.2-3.2a4.5 4.5 0 0 0'
             '-6.4-6.4L12 5.6M14 10a4.5 4.5 0 0 0-6.4 0l-3.2 3.2a4.5 4.5 0 0 0 6.4 6.4L12 18.4"/></svg>')

ICONS = ('<svg class="i-sun" viewBox="0 0 24 24" aria-hidden="true"><circle cx="12" cy="12" r="4.5"/>'
         '<path d="M12 2v2.5M12 19.5V22M2 12h2.5M19.5 12H22M4.9 4.9l1.8 1.8M17.3 17.3l1.8 1.8M4.9 19.1l1.8-1.8'
         'M17.3 6.7l1.8-1.8"/></svg>'
         '<svg class="i-moon" viewBox="0 0 24 24" aria-hidden="true"><path d="M20 14.5A8 8 0 0 1 9.5 4 '
         '8 8 0 1 0 20 14.5z"/></svg>')

TEMPLATE = '''<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{title}</title>
<script>try{{var t=localStorage.getItem("theme");if(t)document.documentElement.dataset.theme=t}}catch(e){{}}</script>
<link rel="stylesheet" href="{root}assets/site.css">
</head>
<body>
<div class="layout">
<aside class="side">
<div class="bar">
<a class="brand" href="{root}index.html">{site}</a>
<button class="theme" type="button" aria-label="Switch between light and dark">{icons}</button>
<button class="menu" type="button" aria-expanded="false" aria-controls="nav">Contents</button>
</div>
<nav id="nav" aria-label="Contents">
{nav}
</nav>
</aside>
<main>
<article>
{body}
</article>
{pager}
</main>
</div>
<script>
(function(){{
var d=document.documentElement;
function dark(){{return d.dataset.theme?d.dataset.theme==="dark":matchMedia("(prefers-color-scheme: dark)").matches}}
document.querySelector(".theme").onclick=function(){{
var t=dark()?"light":"dark";d.dataset.theme=t;try{{localStorage.setItem("theme",t)}}catch(e){{}}}};
var m=document.querySelector(".menu");
m.onclick=function(){{var o=d.classList.toggle("nav-open");m.setAttribute("aria-expanded",o)}};
}})();
</script>
</body>
</html>
'''


class Site(object):
    def __init__(self, docs, out, title, repo, public=False):
        self.docs, self.out, self.title, self.repo, self.public = docs, out, title, repo, public
        self.assets = set()                                 # files in docs/ to copy, relative to it
        self.copies = {}                                    # _repo/ path: a file out of docs/
        self.dangling = set()                               # (page, target) whose file is missing
        self.pages = []
        for base, dirs, names in os.walk(docs):
            dirs[:] = sorted(d for d in dirs if d not in SKIP_DIRS and d[0] not in '._'
                             and not (public and base == docs and d == LAST_GROUP))
            for n in sorted(names):
                if n.endswith('.md') and n[0] not in '._':
                    rel = os.path.relpath(os.path.join(base, n), docs).replace(os.sep, '/')
                    self.pages.append(Page(self, rel))
        self.by_src = dict((p.src, p) for p in self.pages)
        self.index = next((p for p in self.pages if p.out == 'index.html'), None)
        self.groups = self.group()

    def group(self):
        """The sidebar: the top-level pages, then each folder's, internal last; titles in order."""
        groups = {}
        for p in self.pages:
            if p is self.index:
                continue
            folder = p.src.split('/', 1)[0] if '/' in p.src else ''
            groups.setdefault(folder, []).append(p)
        order = sorted(groups, key=lambda g: (g == LAST_GROUP, g != '', g))
        return [(g, sorted(groups[g], key=lambda p: p.label.lower())) for g in order]

    def flat(self):
        return ([self.index] if self.index else []) + [p for _, ps in self.groups for p in ps]

    def nav(self, here, root):
        out = ['<ul>', '<li><a href="%sindex.html"%s>Overview</a></li>'
               % (root, ' aria-current="page"' if here == 'index.html' else ''), '</ul>']
        for g, ps in self.groups:
            if g:
                out.append('<h2>%s</h2>' % esc(group_name(g)))
            out.append('<ul>')
            for p in ps:
                cur = ' aria-current="page"' if p.out == here else ''
                cls = ' class="code"' if p.code else ''
                out.append('<li><a href="%s%s"%s%s>%s</a></li>' % (root, p.out, cls, cur, esc(p.label)))
            out.append('</ul>')
        return '\n'.join(out)

    def linkify(self, svg, root, here=None):
        """A figure whose block names a page of a code group, such as a module, links that name to it."""
        pages = dict((p.stem, p) for p in self.pages if p.code and p is not here)

        def one(m):
            page = pages.get(m.group(1).strip())
            if not page:
                return m.group(0)
            return '<a class="f-link" href="%s%s">%s</a>' % (root, page.out, m.group(0))
        return LINKABLE.sub(one, svg)

    def map(self, page):
        """The figure of page that names the most linked pages: the landing page's map of the docs."""
        best, most = '', 0
        for alt, target in re.findall(r'^\s*!\[([^\]]*)\]\(([^)\s]+)\)', page.text, re.M):
            fig = page.figure(html.unescape(alt), target)
            n = fig.count('class="f-link"')
            if n > most:
                best, most = fig, n
        return best

    def landing(self):
        """The page every other one is listed on, when docs/ has no index.md of its own: the
        architecture's opening and its module map, then every group with each page's first sentence."""
        start = next((p for p in self.pages if p.src == 'architecture.md'), None)
        out = ['<header class="home">', '<h1>%s</h1>' % esc(self.title)]
        if start and start.intro:
            out.append('<p class="lead">%s</p>' % Inline(start)(start.intro))
        out.append('</header>')
        if start:
            figure = self.map(start)
            if figure:
                out.append(figure.replace('<figure class="diagram">', '<figure class="diagram map">', 1))
                out.append('<p class="hint">Each module with a doc of its own opens from the map.</p>')
        out.append('<div class="index">')
        for g, ps in self.groups:
            name = group_name(g) if g else 'Start here'
            cls = ' quiet' if g == LAST_GROUP else ' code' if g in CODE_GROUPS else ''
            out.append('<section class="group%s" aria-labelledby="g-%s">' % (cls, slug(name)))
            out.append('<h2 id="g-%s">%s</h2>' % (slug(name), esc(name)))
            out.append('<ul>')
            for p in ps:
                out.append('<li><a href="%s">%s</a><p>%s</p></li>' % (p.out, esc(p.label), esc(p.lead)))
            out.append('</ul>')
            out.append('</section>')
        out.append('</div>')
        return '\n'.join(out)

    def pager(self, here, root):
        flat = self.flat()
        outs = [p.out for p in flat]
        if here == 'index.html' and not self.index:
            k = -1                              # the generated landing page comes first
        elif here in outs:
            k = outs.index(here)
        else:
            return ''
        prev = flat[k - 1] if k > 0 else None
        nxt = flat[k + 1] if k + 1 < len(flat) else None
        link = '<a class="%s" href="%s%s"><span>%s</span>%s</a>'
        return '<nav class="pager" aria-label="Pages">%s%s</nav>' % (
            link % ('prev', root, prev.out, 'Previous', esc(prev.title)) if prev else '<span></span>',
            link % ('next', root, nxt.out, 'Next', esc(nxt.title)) if nxt else '')

    def write(self, rel, body, title):
        root = '../' * rel.count('/')
        page = TEMPLATE.format(title=esc(title), root=root, site=esc(self.title), icons=ICONS,
                               nav=self.nav(rel, root), body=body, pager=self.pager(rel, root))
        path = os.path.join(self.out, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, 'w', encoding='utf-8') as f:
            f.write(page)

    def hidden(self, rel):
        """Whether a path in docs/ is one the site leaves out: diagrams/, site/, a folder starting
        with _ or ., and internal/ with --public."""
        if rel.startswith('../'):
            return False
        parts = rel.split('/')
        if self.public and parts[0] == LAST_GROUP:
            return True
        return any(p in SKIP_DIRS or p[0] in '._' for p in parts[:-1])

    def outside(self, src):
        """A file out of docs/, copied under _repo/ at its path in the repository."""
        path = REPO_DIR + '/' + os.path.relpath(src, os.path.dirname(self.docs)).replace(os.sep, '/')
        self.copies[path] = src
        return path

    def imports(self):
        """Adds the modules the copied scripts import, by their relative static imports, so a
        script out of docs/ runs with its own modules beside it. An import from a script in docs/
        that leaves docs/ is reported, since it would point above the site."""
        todo = [(rel, os.path.join(self.docs, rel)) for rel in self.assets if rel.endswith('.js')]
        todo += [(path, src) for path, src in self.copies.items() if src.endswith('.js')]
        seen = set()
        while todo:
            path, src = todo.pop()
            if path in seen or not os.path.isfile(src):
                continue
            seen.add(path)
            with open(src, encoding='utf-8') as f:
                code = re.sub(r'/\*.*?\*/|^\s*//.*$', '', f.read(), flags=re.S | re.M)
            for spec in IMPORT.findall(code):
                dep = os.path.normpath(os.path.join(os.path.dirname(src), spec))
                dest = os.path.normpath(os.path.join(os.path.dirname(path), spec)).replace(os.sep, '/')
                top = os.path.dirname(self.docs)
                if (not os.path.isfile(dep) or dest.startswith('..') or os.path.commonpath([top, dep]) != top
                        or not dest.startswith(REPO_DIR + '/') and self.hidden(dest)):
                    self.dangling.add((path, spec))
                elif dest.startswith(REPO_DIR + '/'):
                    self.copies[dest] = dep
                    todo.append((dest, dep))
                else:
                    self.assets.add(dest)
                    todo.append((dest, dep))

    def build(self):
        if os.path.isdir(self.out):
            shutil.rmtree(self.out)
        os.makedirs(os.path.join(self.out, 'assets'))
        for p in self.pages:
            title = self.title if p is self.index else '%s · %s' % (p.title, self.title)
            self.write(p.out, p.body(), title)
        if not self.index:
            self.write('index.html', self.landing(), self.title)
        self.imports()
        files = dict((rel, os.path.join(self.docs, rel)) for rel in self.assets)
        files.update(self.copies)
        for rel, src in sorted(files.items()):
            if os.path.isfile(src):
                os.makedirs(os.path.dirname(os.path.join(self.out, rel)), exist_ok=True)
                shutil.copyfile(src, os.path.join(self.out, rel))
        with open(os.path.join(self.out, 'assets', 'site.css'), 'w', encoding='utf-8') as f:
            f.write(self.css())
        open(os.path.join(self.out, '.nojekyll'), 'w').close()
        return len(self.pages)

    def css(self):
        """The site's style, then the figures' classes from the renderer's own stylesheet."""
        with open(os.path.join(HERE, 'site.css'), encoding='utf-8') as f:
            css = f.read()
        for base, dirs, names in os.walk(self.docs):
            if 'phoscon.css' in names:
                with open(os.path.join(base, 'phoscon.css'), encoding='utf-8') as f:
                    figures = f.read()
                figures = re.sub(r':root\s*\{[^}]*\}', '', figures, count=1)   # site.css owns the tokens
                return css + '\n' + figures
        return css


USAGE = 'usage: build.py <docs> [--out DIR] [--title NAME] [--repo URL] [--strict] [--public]'


def main(argv):
    if not argv or argv[0].startswith('-'):
        raise SystemExit(USAGE)
    docs = os.path.abspath(argv[0])
    out = os.path.join(os.path.dirname(docs), '_site')
    title = os.path.basename(os.path.dirname(docs))
    repo = None
    strict = public = False
    i = 1
    while i < len(argv):
        if argv[i] == '--strict':
            strict = True
            i += 1
        elif argv[i] == '--public':
            public = True
            i += 1
        elif argv[i] in ('--out', '--title', '--repo') and i + 1 < len(argv):
            if argv[i] == '--out':
                out = os.path.abspath(argv[i + 1])
            elif argv[i] == '--title':
                title = argv[i + 1]
            else:
                repo = argv[i + 1].rstrip('/') + '/'
            i += 2
        else:
            raise SystemExit(USAGE)
    if not os.path.isdir(docs):
        raise SystemExit('build.py: %s is not a folder' % docs)
    if os.path.commonpath([docs, out]) == docs:
        raise SystemExit('build.py: the site cannot be written inside docs/')
    site = Site(docs, out, title, repo, public)
    n = site.build()
    for src, target in sorted(site.dangling):
        print('build.py: %s: dangling link: %s' % (src, target), file=sys.stderr)
    print('wrote %d pages to %s' % (n, out))
    return 1 if strict and site.dangling else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
