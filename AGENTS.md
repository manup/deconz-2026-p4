# AGENTS.md

Read this first. It points at the document that owns each subject and restates
none of them. **If `AGENTS.local.md` exists, read it next**: it keeps the bench, its
rules and how to run p4 on it, outside the tracked tree. It holds current facts only,
never a log of runs.

## Read before you

| Before you… | Read |
| --- | --- |
| arrive | `README.md`, then `docs/internal/plan.md` |
| change code | `docs/internal/coding-rules.md` |
| add a module or an actor | `docs/internal/architecture.md`, `docs/architecture.md` |
| move code between layers, or add a layer | `docs/internal/layers-plan.md` |
| add or change a suite | `docs/internal/testing.md` |
| find out what is built | `docs/internal/status.md` |
| change the interview | `docs/internal/interview-parity.md` |
| change the binding rounds | `docs/internal/binding-parity.md` |
| change how items are read | `docs/internal/read-parity.md` |
| change what p4 answers to a device's frames | `docs/internal/answer-parity.md`, `docs/internal/zcl-server-plan.md`, `docs/internal/ddf-quirks.md` |
| change how a device is deleted | `docs/internal/delete-plan.md` |
| change how items are written, state changes | `docs/internal/state-change-parity.md` |
| define an item, change what a script or a request may set on one | `docs/internal/item-definitions.md` |
| change what is kept in zll.db | `docs/internal/keep-parity.md` |
| add or change a command, its format | `docs/internal/ddf-commands.md` |
| build the REST API or WebSocket | `docs/internal/http-plan.md`, `docs/internal/http-parity.md` |
| build `/lights` | `docs/internal/lights-plan.md` |
| build `/sensors` | `docs/internal/sensors-plan.md` |
| build `/groups` or scenes | `docs/internal/groups-plan.md` |
| build rules or schedules | `docs/internal/rules-plan.md` |
| build `/resourcelinks` | `docs/internal/resourcelinks-plan.md` |
| build `/alarmsystems` | `docs/internal/alarm-plan.md` |
| make homebridge-deconz work on p4 | `docs/internal/homebridge-plan.md` |
| make Home Assistant's deCONZ integration work on p4 | `docs/internal/homeassistant-plan.md` |
| build the network map | `docs/internal/network-map-plan.md` |
| build graphics: floor plans, device pictures, their library | `docs/formats/graphics.md`, `docs/guides/floor-plan.md`; the owner's plan for them is local, `AGENTS.local.md` says where |
| build or change vgor, the graphic tools in `tools/vgor/` | `docs/internal/vgor-plan.md` |
| change the graphic format | `docs/formats/graphics.md`, then `node tools/grph/spec.mjs tables` |
| build the web app | `docs/internal/webapp-plan.md` |
| write or change the documentation | `docs/internal/docs-plan.md` |
| plan the public release, find what parity still lacks | `docs/internal/release-plan.md` |
| change when a DDF is compiled, the DDF arena | `docs/internal/ddf-load-plan.md` |
| touch the DDF interpreter | `docs/internal/ddf-js-survey.md`, `docs/internal/ddf-fixes.md` |
| add or change a DDF function, or move one into JavaScript | `docs/internal/ddf-function-scripts.md` |
| touch `vendor/` | `vendor/MANIFEST`: nothing there is edited |

## How work is done here

- Every suite green and both audits clean before a change is done, in the plain
  build and the `address` and `thread` sanitizer builds for a milestone.
- A decision the owner takes goes the same day into the document it concerns:
  `docs/internal/plan.md` §2 says which, and how a record is kept. A lesson a milestone
  teaches goes into `docs/internal/plan.md` §5.
- Code comments name no document of this tree, nor a number the plan once gave
  (`coding-rules.md` §6).
- `vendor/` is never edited. A u_* library is extended in an `_ex` module of this
  tree, a feature branch of the library being the last resort (`coding-rules.md` §1);
  what phoscon_zbstack lacks is asked of that project. Open needs are
  `docs/internal/status.md` §3.
- phoscon_zbstack is a separate project (`docs/internal/plan.md` §1): it is used through its
  interfaces, pinned, and what this tree needs from it is asked of that project.
- No RCP is opened from this tree until M6 (`docs/internal/plan.md` §5.1). The bench's
  rules are the deCONZ prototypes' and its owner's.
- `docs/architecture.md` and its figures are the coarse picture for the owner, and the
  map of the documentation site (`docs/internal/docs-plan.md`): a change that adds,
  removes or rewires a module, an actor or a message updates the figure's script in
  `docs/diagrams/` and its page in the same change, and `python3 docs/diagrams/all.py
  --check` passes. The published pages say the current fact only, in a lean sentence or
  two, never a log of changes, which is git's (2026-11-23).
- Small commits, one concern each, with the documents they change, made freely once
  green, without asking (2026-11-18). Push only when the owner asks. A commit message
  carries no Co-Authored-By line, here nor in the owner's libraries (2026-11-18).
