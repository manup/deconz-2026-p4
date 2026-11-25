# AGENTS.md

Read this first. It points at the document that owns each subject and restates
none of them. **If `AGENTS.local.md` exists, read it next**: it keeps the bench, its
rules, its RCPs and what is under way, outside the tracked tree.

## Read before you

| Before you… | Read |
| --- | --- |
| arrive | `README.md`, then `docs/plan.md` |
| change code | `docs/internals/coding-rules.md` |
| add a module or an actor | `docs/internals/architecture.md`, `docs/module-map.html` |
| move code between layers, or add a layer | `docs/internals/layers-plan.md` |
| add or change a suite | `docs/internals/testing.md` |
| find out what is built | `docs/status.md` |
| change the interview | `docs/internals/interview-parity.md` |
| change the binding rounds | `docs/internals/binding-parity.md` |
| change how items are read | `docs/internals/read-parity.md` |
| change how items are written, state changes | `docs/internals/state-change-parity.md` |
| define an item, change what a script or a request may set on one | `docs/internals/item-definitions.md` |
| change what is kept in zll.db | `docs/internals/keep-parity.md` |
| add or change a command, its format | `docs/internals/ddf-commands.md` |
| build the REST API or WebSocket | `docs/internals/http-plan.md`, `docs/internals/http-parity.md` |
| build the web app | `docs/internals/webapp-plan.md` |
| write or change the documentation | `docs/internals/docs-plan.md` |
| touch the DDF interpreter | `docs/internals/ddf-js-survey.md`, `docs/internals/ddf-fixes.md` |
| touch `vendor/` | `vendor/MANIFEST`: nothing there is edited |

## How work is done here

- Every suite green and both audits clean before a change is done, in the plain
  build and the `address` and `thread` sanitizer builds for a milestone.
- A decision the owner takes goes the same day into the document it concerns, with
  the owner's words and the date, unnumbered: there is no index of decisions
  (`docs/plan.md` §2 says which document holds what). A lesson a milestone teaches
  goes into `docs/plan.md` §5.
- Code comments cite no index of the plan (decisions, goals, the actor layout, open
  needs, milestones): a comment says the reason in words, or names a document.
- `vendor/` is never edited. A u_* library is extended in an `_ex` module of this
  tree, a feature branch of the library being the last resort (`coding-rules.md` §1);
  what phoscon_zbstack lacks is asked of that project. Open needs are
  `docs/status.md` §3.
- phoscon_zbstack is a separate project (`docs/plan.md` §1): it is used through its
  interfaces, pinned, and what this tree needs from it is asked of that project.
- No RCP is opened from this tree until M6 (`docs/plan.md` §5.1). The bench's
  rules are the deCONZ prototypes' and its owner's.
- `docs/module-map.html` is the coarse picture for the owner: a change that adds,
  removes or rewires a module, an actor or a message updates it in the same change,
  and its date. Its header is one lean sentence and a date, never a log of changes,
  which is git's (the owner, 2026-11-23: "I'd expect one or two VERY LEAN sentences
  max").
- Small commits, one concern each, with the documents they change, made freely once
  green (the owner, 2026-11-18: "you can always commit freely doesn't need my
  approval"). Push only when the owner asks. A commit message carries no
  Co-Authored-By line, here nor in the owner's libraries (the owner, 2026-11-18: "drop
  them too in future commits").
