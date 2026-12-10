# The documentation: a site from docs/

The owner, 2026-11-25: "lets check with the other session suckless-docs in which I'
establishing a system to update the docs for various projects. also build a temporary
documentation for p4 prototype as README + html docs, I'd like to bring this in this
project now, so once we publish the repository on github later on the html docs can be
served via github pages. lets plan first to get our documentation in shape".

So p4 takes the suckless-docs system (a project of its own, not part of this tree): plain
Markdown under `docs/`, made into a static site by its `site/build.py`, its figures drawn by
`figure.py` from scripts that are checked against the code. p4 is the first project to take
it. Its guides, its tools and the trial set it wrote from p4's source are that project's;
the copies here stay unchanged so that they can be refreshed, and what does not fit p4 is
told to that project, not changed here.

## 1. The layout

```
README.md                  the first visit: what p4 is, how to run it
docs/
  architecture.md          the shape; its module figure is the map of the docs
  modules/                 a page per module, named after it
  concepts/  flows/        ideas and paths that cross modules
  api/                     the REST API, a page per resource
  formats/                 the file formats p4 defines, each its specification
  tools/                   the tree's tools for a user, a page each: vgor's reference
  guides/                  a task done end to end: a user's own floor plan
  internal/                plans, status, rules, the parity notes: the project's own
  diagrams/                each figure's script and brief, figure.py, phoscon.css
  images/                  each figure as PNG and SVG, committed
  site/                    build.py and site.css
.github/workflows/pages.yml
```

The HTML is not committed: `python3 docs/site/build.py docs --public` writes `_site/` here, and the
workflow builds the same on a push to main once the repository is public and Pages is set to
GitHub Actions.

## 2. Decided

The guides' rule that a page is no ledger of decisions holds for the published pages, not
for `internal/`, which keeps the owner's decisions as `plan.md` §2 says (the owner,
2026-11-25); leaner as the code takes them over (2026-11-28). The published pages say the
current fact only.

The project's own pages are `docs/internal/`, `plan.md` and `status.md` among them, and the
architecture's module figure is the map of the modules (2026-11-25).

The deCONZ this tree follows is deCONZ v2, never "legacy" (the owner, 2026-11-30: "in code,
comments and the docs legacy deCONZ should be called deCONZ v2 to make it clear which major
version we refer to"); the owner's words quoted keep theirs.

An API page tags a call's **Origin** only when it is new, p4's own; a call deCONZ v2 has
carries no tag, its page saying once that the calls answer as deCONZ v2 does (the owner,
2026-11-30: "perhaps we should just mark the fcuntionality here which actually is new").

The REST API's key is the API key, `<apikey>` in a path, never a bare "key", which a
body's JSON keys, the network key and the link keys also are (the owner, 2026-11-30).

The owner, 2026-11-25, on contributions: "its a prototype, no contribution but open
source". The README says so.

A page may run the web app's own script: `formats/graphics.md` plays its figures with
`webapp/js/grph-figures.js`, and `api/graphics.md` plays the library's
devices on their own, as a grid. suckless-docs' build copies what a
page's raw HTML names by `src` or a `<link>`'s `href`, from outside `docs/` too, into
`_repo/`, and its workflow publishes on every push to main (2026-12-01).

A page's figure settings are the JSON of its element `#grph-figures`, by each still's name (its
file's name without `.png`): `{file, symbol, size: [w, h], inputs, instances, controls, actions,
cycle, ease, label}`.
- `file` names a graphic as the library does (`opening/door`); a symbol is played alone, given
  `inputs`; a drawing's instances take theirs from `instances`, by chain.
- A control is `{input, label, instance, divisor, unit, values}`: a bool a check box, a number a
  slider, a trigger a button, a colour a choice of a few of each colour mode, a number with
  `values` a button for each. A value may be a preset, `{label, inputs}`, a button giving each of
  its inputs, as two items of one device that move together.
- With `actions`, toggle, on and off sent by a gesture switch the instance that sent them.
- `cycle`, `{steps, every, offset}`, plays the graphic alone: its first step at once, the only
  one under reduced motion; cycles hold while the page is hidden. `ease` is in ms.
- `grid`, a list of figures, puts them in place as a grid, each captioned by `caption` or its
  file's name; what the grid gives besides is each figure's unless the figure gives its own.
  `cell`, the mm a cell spans, draws the grid's graphics at one scale.
- The canvas's text is `label` or the still's, then each control's value, so a screen reader
  hears what the picture shows; the last few events the graphic sent are told under it.

The owner, 2026-12-01: "I really like the graphics within the docs, and would like to see 3
times as much, especially the animated ones or with state machines, lets lighten up prose where
graphics would descripe it better, be creative." So a figure may move on the site: a state
machine played through a case, a token along a path, a timeline. What moves
is drawn by `docs/diagrams/motion/`, in a folder of its own so that `all.py` does not run it as a
figure, and hidden in the still: the PNG, GitHub's view and a reader asking for less motion get a
complete figure, and `--check` stays byte-exact. Its timing is a claim on the code as its labels
are, told in the brief's `Motion:` line. `node test/tools/figure_frames.mjs` shoots a figure at
chosen times of its loop, in either theme, to check it. suckless-docs has no motion; the package is
offered to that project, not its files changed here.

The owner, the same day, of what came of it: "Oha this wasn't really my intention the more
graphics were meant for the formats/graphics.html page to better see the capabilities. However I
like many of the new graphics on the other pages, only the wording has suffered a bit which is
unfortunate also sequence diagram animations are too distracting." So the other pages keep their
new figures, a sequence is still, and their prose is set right again: plain, whole sentences
before brevity. The format page's examples stay as they are: each part of the format a reader
can play, and the library's devices.

## 3. Steps

Each a commit of its own, every suite green after it.

1. The tools, copied unchanged: `build.py` and `site.css` into `docs/site/`, `figure.py` and
   `phoscon.css` into `docs/diagrams/`, `pages.yml` into `.github/workflows/`; `_site/` and
   `__pycache__/` ignored. A figure's check reads the tree from the nearest `.git`, so it
   needs no `--root` here.
2. The move to `docs/internal/`, and every path that names it: AGENTS.md, the README,
   the comments in `src/` and `test/`, the audits.
3. The trial pages and figures brought in, every figure's check run against this tree. A
   page that fails one, or that covers what changed since it was written (joining, the
   brightness and colour commands, the device's own items, the web app's controls), is
   written again and reviewed, each by a fresh agent, as the system's workflow asks; the
   rest stay as the owner read them. New: `modules/webapp.md`, `api/config.md`. The trial's
   `internal/coding-rules.md` and `testing.md` are copies of this tree's and are not brought.
4. The README, written again from the system's guide.
5. The published pages scrubbed of the bench: no serials, PANs, keys, addresses or local
   paths. `AGENTS.local.md` stays outside the tree.
6. `module-map.html` retired, AGENTS.md pointed at the new paths and the figure.

The owner, 2026-11-25, on the memory figure against the budget: "memory figure should als
be part of public page"; it stays on `concepts/memory.md`. On the pages still to write:
"pages for zcl and aps would be good, store and app aren't needed right now".

The owner, 2026-11-25: "in the public html site the internals shouldn't be shown
(section INTERNAL)", and: "the internal files should just be .md files not parth of any
html". No build makes HTML of `internal/`: the site is always built with `--public`
(suckless-docs' build has it since the same day), its links into `internal/` going to the
Markdown in the repository. Locally:
`python3 docs/site/build.py docs --public --repo "file://$PWD/" && open _site/index.html`.

## 4. Where it stands, 2026-11-25

Steps 1 to 6 are done. The site builds into 36 pages: the architecture, eleven module pages
(core, webapp and zcl new), the Zigbee flow, memory, APS requests, `/devices` and `/config` (new), and
`internal/`; 50 figures, each current and its names in the tree, held by `audit.docs`, the
build by `audit.site`. The README was written again and reviewed. The owner's word was
"we might need to document more or some details different": `modules/zcl.md` and `concepts/aps.md` were written and reviewed the same day.

## 5. Open

- suckless-docs has no guide for a tool's reference or for a how-to. `tools/vgor.md` takes
  `api.md`'s shape, a command as a call, and `guides/floor-plan.md` is written as steps
  each with how to see it worked; both were written, reviewed and tried by agents as its
  workflow asks (2026-12-03). The two kinds are to be told to that project.

- Whether `api/devices.md` marks the answers p4 adds (the commands listing, a request, the
  handled event) as provisional until the owner confirms them; proposed: yes.
- The repository's URL: the workflow passes it to the build itself, from GitHub.
