# Testing

What the suites are, what each level proves, and how a new one is added without the
tree growing a pile of unrelated tests (G13). **After reading** you know where a
test belongs and how to run every level.

## 1. Running

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build
ctest --test-dir build --output-on-failure          # every level
ctest --test-dir build -L unit                      # one level: unit, integration, fuzz, audit

cmake -S . -B build-address -G Ninja -DDECONZ_SANITIZE=address   # ASan and UBSan
cmake -S . -B build-thread  -G Ninja -DDECONZ_SANITIZE=thread    # TSan
```

Before a milestone is called done, all three builds pass every suite.

## 2. Levels

Each level is a directory under `test/` and a ctest label. A suite belongs to
exactly one level, chosen by what it needs:

| Level | Directory | Needs | Proves |
| --- | --- | --- | --- |
| unit | `test/unit/` | one module's core; no thread, no clock | every transition, bound and error path of that module |
| integration | `test/integration/` | the real runtime and its threads, or the `deconz` process itself | that actors work together (order, deadlines, delivery), and that the process stops on a signal and exits as stated |
| sim | `test/sim/` | the network (`Zigbee`) and simulated devices, each a phoscon_zbstack `Zb_Stack` on a loopback radio, on one thread on the suite's own time | that the network does what a coordinator must, against real stacks, the same on every run |
| fuzz | `test/fuzz/` | one module's core | that its invariants hold for any input (§4) |
| audit | `test/audit/` | the source tree | the rules of `coding-rules.md` a machine can check |
| webapp | `webapp/test/` | Node's own runner (`node --test`), no package; not run where no Node is found | the page's modules without a browser: its formatting, its state, and its link to p4 on a fake socket and clock (`webapp-plan.md` §7) |
| vgor | `tools/vgor/test/` | vgor's own harness on the platform layer; its unit, integration and fuzz suites under one label | vgor's parts each alone, its commands as the program runs them, and vgor held to the format's page, its conformance cases and the library (`vgor-plan.md` §5, §6) |
| webapp | `tools/grph/test/` | the same, as `tools.grph`, compiling through vgor (`VGOR` names it) | the format's page: its tables and its octets as `grph.js` writes them, its own examples compiled to their files, each figure's still, linked files and controls, and the colours it gives among its control's choices (§15); the `/graphics` page's grid: its still, its files linked and none of the owner's floor, each step's inputs its graphic's and in range, no two graphics stepping within 200 ms, and the still's drawing whole |

**The platform's suites** (`unit.pl_*`) are unit suites whose module is the system's
own: `unit.pl_net` uses the clock and real sockets, on one thread. A suite that opens a
socket binds the loopback only, 127.0.0.1 or ::1, at a port the system picks (port 0,
read back), never a fixed port or the any address, so suites run side by side and
beside a running `deconz`.
`unit.tls` and `unit.crypto` need an OpenSSL 4 or 3 on the system (`openssl.c` lists where it
looks); `unit.tls` fails without one. CMake registers both once more for each major it finds,
`unit.tls.openssl3`, `unit.tls.openssl4`, `unit.crypto.openssl3` and `unit.crypto.openssl4`, each given its libssl and libcrypto by
path, so both are tested where both are (on the bench, Homebrew's `openssl@3` and
`openssl@4`): two suites fewer where none is found beside the one `unit.tls`
opens than on the bench. Each makes its certificates in its own directory under the
build tree.

**Simulated devices** (the owner, 2026-11-15) imitate real ones: small, throwaway
applications on phoscon_zbstack, end devices or routers built from a device's DDF and
later from sniffer logs too, which run on the loopback radio, or on a ConBee or XIAO
over USB with real Zigbee traffic, so that test cases are made against devices that
behave like real ones. They are not a level but what the sim suites, and later the
bench, run against: `test/devices/`, one profile module per real device
(`dev_ledvance_plug.c`) over a small runtime (`dev_device.c`), each a phoscon_zbstack
router or end device on a loopback radio or an RCP. They are throwaway by intent, so
they have no unit suite of their own (the suites that use them are theirs), but they
keep to the audits. `devsim` (`dev_main.c`) runs one on an RCP; its state file holds
the network key. Their ZCL is written as octets from the Cluster Library's tables and
shares no code with `src/`, so a codec bug cannot cancel out between the two sides.

**Fixtures** are real data a suite reads, under `test/fixtures/`, each with a README
saying where it came from: `test/fixtures/ddf/` holds deCONZ v2 DDFs, unchanged, for
`unit.ddf_scan`, `unit.ddf_load` and `sim.model`; `test/fixtures/js/` holds one-line programs and what
deCONZ v2's own Duktape gives for them, the expected values of `unit.js`, and every
distinct script of deCONZ v2's DDFs with what Duktape gives for each against 18 scripted
hosts, those of `unit.js_corpus`; `test/fixtures/items/` the values a script sets on
an item with what p4's rules make of them (`item-definitions.md` §4), written by
`test/tools/item_rules.py`, the rules stated apart from the C, those of
`unit.model_item`; `test/fixtures/zcl/` ZCL character and octet strings with the text a
script's `Attr.val` holds of them in deCONZ v2 under Qt, those of `unit.zcl_codec`, and
Xiaomi special reports with the element deCONZ v2's walk finds in each, those of
`unit.function_scripts`; `test/fixtures/json/` values,
texts and keys with the octets deCONZ v2's `Json::serialize` writes for them under Qt, those
of `unit.json_write`; all made by throwaway programs outside the tree. `test/fixtures/webapp/`
holds the snapshot p4 writes for `GET /stats` from fixed inputs, which `unit.stats_json`
requires octet for octet and the page's own suite reads. **Tools** under `test/tools/` are not suites:
`ddfscan` reads a DDF directory as deconz does and answers a match, for measuring the
whole deCONZ v2 corpus; `webapp_preview.py` serves the web app's page with made-up values,
without an RCP or devices, and `webapp_shoot.mjs` shoots a page in headless Chrome, light,
dark and at 375 px, each of its pages by its address.

Planned, added with the milestone that needs them (`docs/internal/plan.md` §5.1):
**compat**, REST and WebSocket answers compared with deCONZ v2 (M5); **hil**,
the bench with an RCP (M6). No directory exists before its first suite.

## 3. Rules for a suite

- **One suite per module** at the unit level, named after it (`unit.sup` for
  `src/app/sup.c`). A new check for that module goes into its suite, under a
  function named for the behaviour it covers.
- **Each check says what it proves**, in words: `CHECK(cond, "a full table refuses
  a new timer")`. Failures print it with the place, and the suite carries on.
- **A bug found is a check added** to the suite of the module that had it, before
  the fix.
- **No sleeps for synchronisation**: an integration suite waits on a semaphore the
  code under test posts. Deadlines in a suite are short (200 ms) and named.
- One process per integration scenario (the runtime is one per process): the
  scenario is the suite's argument, and each is its own ctest entry. Scenarios that
  build on each other (`integration.zigbee_store.first`, `.second`, `.damaged` on one
  file) are ordered with ctest fixtures.
- A suite's database is a file in the build directory or `:memory:`, never the
  bench's zll.db.

## 4. Fuzzing

libFuzzer is part of the harness, for robustness (the owner, 2026-11-15). Each fuzz
target is libFuzzer's `LLVMFuzzerTestOneInput` over one module's core,
and checks the module's invariants after every step with `FUZZ_REQUIRE`, which
aborts so the fuzzer keeps the input. A target states its invariants in its
header comment. The targets today:

| Target | Holds |
| --- | --- |
| `fuzz_sup` | a command names an existing component and a new step; nothing happens once stopped; a stop always ends |
| `fuzz_arena` | allocations lie inside the arena, aligned, never overlapping a live one; refusals change nothing |
| `fuzz_u_sstream_ex` | a number read in any base is the C library's `strtoull` of its digits, out of range exactly when that is; hex of any width and case reads back as its value; a put fits whole or writes nothing |
| `fuzz_dc_str` | a field of any content reads as text inside it, terminated, or as empty; a text set reads back as itself or is refused exactly when it does not fit, the field unchanged; caseless equality is ASCII folding, symmetric |
| `fuzz_dc_time` | any octets read as an ISO 8601 time or refused, a time read within 1970 to 9999, a day's offset either side; a UTC time as `DcTime_UtcText` writes it, with any milliseconds and a Z, reads back as itself |
| `fuzz_u_base64_ex` | a decode of any octets stays within its buffers and writes nothing past outlen, past 0x7f or into none gives 0, else at most outlen - 1 octets, terminated; a refused one leaves none of its octets; any octets encode whole in `U_BASE64_ENCODED_SIZE`, are refused in less, and decode back |
| `fuzz_dc_digest` | SHA-1's digest of any octets is the same however they are split between updates |
| `fuzz_http_parse` | a request head of any octets, half of them heads of real pieces: nothing read past the input, a head read whole has every view inside it, a part of it waits for more and the head arriving in pieces reads as it does whole; a query's parameter found lies inside the query |
| `fuzz_http_ws` | a WebSocket frame head of any octets: nothing read past them, one read whole inside them with a control frame final and short, any shorter part of it waiting; a head written from any choices reads back as written, masked or not; masking twice gives the octets back; a key accepted only at a key's length |
| `fuzz_http_events` | which client holds which event slot under any lends, events, returns, sends and drops: a slot's count is its holders', a client holds at most two and never one twice, the slots in use are those lent or held and never past the cap, and a call says free exactly the slots it took out of use |
| `fuzz_http_conn` | the connection machine under any octets, answers, sends, time and closes, and as a WebSocket under any client frames, frames sent and closes (a quarter of the runs start upgraded): the input within its room, what is pending inside the machine's buffer or the answer's or frame's body, a request handed out waiting with its body inside the input, a frame sent only between frames, a closed connection doing nothing, and time ending every state but a request's wait for its answer, a WebSocket's too once its peer reads nothing |
| `fuzz_http_root` | a request's path as a path under a web root, over any octets, half of them real and hostile pieces: one taken is terminated within its room, never empty nor starting with `/`, of no empty or dot-led segment and no backslash, colon or control octet; decoded once, so written back with each `%` escaped it reads as itself; a refusal leaves its room empty, and a smaller room takes it alike exactly when it fits |
| `fuzz_json_write` | under any calls and buffer sizes nothing is written past the buffer, a refusal is kept, and a finished text is well-formed UTF-8 without a raw control that CJ parses whole, its primitives true, false, null or JSON numbers |
| `fuzz_dc_atom` | against a list of the texts added: one id per text, kept all the run, each reading back as its text; an add refused exactly when too long or without id or pool left; the counters agree |
| `fuzz_timer_table` | the table agrees with a model of it: full exactly when the model is, expiry in deadline order |
| `fuzz_zigbee_requests` | every request taken leaves exactly once; sent requests' tags are unique and never the stack's own |
| `fuzz_zigbee_state_db` | the saved-state reader over any rows: a refused read leaves the state empty, an accepted one is within the stack's bounds and writes back and reads again the same |
| `fuzz_zigbee_save` | whenever no write is due, no outgoing counter is a quarter of the bank past the state last written, and no change of identity is left unwritten |
| `fuzz_args` | the option parser over any argument list: a refusal names an argument there is; what it accepts lies inside argv, a channel is 0 or 11 to 26, and a permit at most 254 s |
| `fuzz_zigbee_channel` | the channel choice over any scan report: a primary channel, measured unless none was, and none measured more than 3 dB quieter |
| `fuzz_zdp_codec` | the device profile responses: a refusal leaves the output as it was; accepted endpoints and clusters are within the model's limits and inside the input, a simple descriptor's own length exactly its fields, and one alone, as zll.db keeps it, written back octet for octet; a binding table's records within its count and the model's room, inside the input, short of either only when one was malformed |
| `fuzz_zcl_codec` | a Read Attributes Response: accepted records fit their room, each value of its type's length, together exactly the payload; a string's text is terminated; the same octets read as a report's or a response's attributes one by one, each record moving on within the frame; read as a Read Reporting Configuration Response, no more records than asked, inside the payload |
| `fuzz_interview` | any event sequence, of the current step or older ones, Basic's answer naming up to 4 reads before the match: one request out at a time, no state over its attempts, a read sent is one Basic's answer named, a stale event changes nothing but its count, and deadlines alone end any interview |
| `fuzz_bind_round` | the binding rounds over any events and answers, of the current step or older ones, a groupcast binding with a group or none, records marked to unknown devices or not: one request out at a time, a stale event changes nothing but its count, the iterators within the bindings and reports, a frame of at most six records of the binding at hand and one manufacturer code, a deadline while a round runs, and deadlines alone end a round |
| `fuzz_item_read` | a device's reads over any visits and events, of the current step or older ones, at any time: a send comes with a new step and names an item of the visit, a running visit has a deadline, a stale event changes nothing but its count, and deadlines alone end a visit |
| `fuzz_state_change` | a state change over any events at any time, with sends or without: a send names one of its sends, a write or a read one of its targets, a write never a target the sends set, and each leaves it sending; an ended change sends nothing and stays ended; an open one always has a deadline, never past its end; deadlines alone end it by its timeout |
| `fuzz_model_group` | `config/group`'s allocation over any text, default and groups there: the text terminated within 64 octets, at most 8 entries, no two live groups at one address, a group made at 20000 to 24999 or at an id the text names, a second allocation changing nothing unless an id is named twice; deCONZ v2's uniqueids and gids read back as written |
| `fuzz_ddf_index` | a DDF's identity from any text, half of it a real one damaged: a file not added leaves the index as it was; one added has its pairs and strings inside the pool, is found by its first pair, and a DDF with a matchexpr is never chosen |
| `fuzz_ddf_compile` | a DDF compiled from any text, half of it a real one damaged: a refusal says why and leaves the arena as it was; a device made lies in the arena, every sub-device with a type and named items, every function within its limits |
| `fuzz_device_parse` | any frames from a device whose resources a small DDF made, three in four a real one damaged: the resources stay as made, every item keeps a value of its type, every run's scratch is rewound, and every item event names an item of the device |
| `fuzz_js` | any source, half of it a real DDF script damaged: a compile and a run end within the limits in a status that names its error, a refused compile leaves the arena as it was, and a program runs the same twice |
| `fuzz_zigbee_msg` | the message readers never read past a message, accept only values in range, and what they accept writes back and reads again the same; half the inputs are valid messages damaged on purpose, so replay reaches every field |

- **Default build**: each target is linked with `fuzz_replay.c` and runs in ctest
  over 20 000 pseudo-random inputs from a fixed seed, or over the corpus files it
  is given.
- **`-DDECONZ_FUZZ=ON`**: each target is linked with libFuzzer, ASan and UBSan, to
  be run for as long as wanted (`./build-fuzz/test/fuzz_sup corpus/sup/`). This
  needs an LLVM clang with libFuzzer: Linux, or Homebrew's llvm on macOS; Apple's
  clang lacks it (`docs/internal/status.md`).
- An input libFuzzer finds is kept under `test/fuzz/corpus/<target>/` and replayed
  in ctest from then on (none yet).
- Every parser that takes outside input (ZCL frames, REST bodies, DDF files, JS)
  gets a target when it is written.

## 5. Audits

- `audit.source` (`source_audit.py`): in `src/`, system includes outside the
  platform layer, C library calls, includes from a layer above, and outside the base
  and platform layers a loop that walks text to its terminator; in `src/` and
  `test/`, the conditional operator and the license block.
- `audit.vendor` (`vendor_audit.py`): `vendor/` is byte-identical to
  `vendor/MANIFEST`, with no file unlisted.
- `audit.webapp` (`webapp_audit.py`): in `webapp/`, markup made from text
  (`innerHTML` and its kin), `eval` and its kin, a URL of another host, an inline
  script or style, and the license block.
- `audit.docs` (`docs/diagrams/all.py --names`): every name a figure of the
  documentation shows, a path or a symbol, is still in the tree. Whether a figure's
  picture is current is `all.py --check`, which needs a Chrome and is run by hand.
- `audit.site` (`docs/site/build.py --public --strict`): the documentation's site
  builds as GitHub Pages publishes it, into the build's `test/site/`: without
  `internal/`, its links into it going to the repository, and no link or image to a
  file that does not exist.
