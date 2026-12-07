# The public release: what parity still needs

2026-11-29, brought up to date 2026-12-03. What p4 lacks before it is made public, measured
against deCONZ v2: the REST plugin at `a844cd16`, the app at `654b80e` and `std_otau2`, read
from their dispatch and handlers, not from their documentation. What p4 has is `status.md` §1
and the parity documents. A public release is a tech demo, not open to contribution
(`AGENTS.local.md`). It keeps G4: existing apps work unchanged on it, and a deCONZ v2
installation's zll.db is used further without a device paired again. p4 forms a network of
its own today, so its devices join again; whether taking deCONZ v2's network over is a
condition of the release is §6 question 5.

## 1. What a client breaks on

The gaps an app meets in its first hour, in the order they hurt.

1. **A group's colour.** A light's state is whole but Philips' and Müller's effects,
   `gradient`, `music_sync`, `speed` and `ontime` (2026-11-29, `lights-plan.md`). A group's
   `action` takes deCONZ v2's keys but `ontime`, `onoffcontrol`, `bri` `"stop"` and a covering's `open` (2026-11-30,
   `homebridge-plan.md` step 2); `PUT /lights/<id>/config` takes deCONZ v2's leaves (step 3), and
   `PUT /lights/<id>` its name (2026-12-01). Then a light deleted (`DELETE /lights/<id>`) and a
   light's state in a scene (`…/scenes/<sid>/lights/<lid>/state`).
2. **Switches.** `buttonevent` from what a switch sends, by the DDF alone: a sub-device's
   `meta` and buttons, which the DDF compiler skips today but for `buttonevents`. Introspect
   answers from those (2026-12-01, `homebridge-plan.md` step 6). deCONZ v2's `button_maps.json`
   is not read: its switches are to be ported to DDFs, as the Hue dimmer's already is, the C++
   handlers' the harder part (the owner, 2026-11-30: "we'll ignore button_maps.json a goal for
   later is to get rid of it by bringing all the file does to DDFs itself. for some switches
   like the Hue dimmer this is already done. the ones in button_maps.json can often be ported
   more easy to DDF only, the tricker part are some in C++ hard coded handlers. But that's not
   a problem for today"). Then the switch-to-group bindings, `devicemembership`, and
   `scene-called` when a switch recalls a scene. The parse already takes `zcl:cmd`. Remotes are
   the most common sensor, and no remote works without this.
3. **A device's own items after the interview.** `attr/name`, `swversion`, `lastseen`
   and `lastannounced` are `""`, and `lastseen` sends no `attr` event. A device's items
   are not parsed from its frames once it is interviewed, so a change of firmware matches
   no new DDF. `productid` needs the compiled DDF to keep its product.
4. **Size.** The device table holds 64 devices (`MODEL_DEVICE_MAX`), the core queue 64
   messages, and the runtime 2 MiB: a deCONZ v2 installation with 150 devices does not fit.
   The DDF arena is sized for 150 since 2026-11-30 (§6 question 3).
   Size them for a stated network size within the memory budget (`coding-rules.md` §4),
   then run a full bench network for a day. The owner's channel 15 network (a copy of its
   zll.db run with `--dev=none`, 2026-11-30): 79 devices, of which 64 kept and 7 left
   out, so 21 of its 42 lights and 47 of its 101 sensors served; and 3505 API keys in
   `auth`, of which `REST_KEYS_MAX` 256 taken in the table's own order, the oldest. That
   network is a development one, its keys no installation's measure (the owner, 2026-11-30:
   "note the channel 15 zll.db from my messy development network it has way too much api
   keys in it, which are mostly stale"). Still proposed, as a table past 256 drops the newest:
   the keys read most recently used first (`lastusedate`).
5. **Keys from another host.** p4 has the unlock. It lacks the gateway password's HTTP
   Basic, the HMAC challenge (`GET /api/challenge`), `DELETE /config/whitelist/<key>`, and
   `PUT` and `DELETE /config/password` (`http-parity.md`, keys).
6. **`/config` whole.** p4 gives the keys a client needs to find it. Still to come:
   `name` set by a client, `zigbeechannel` and `panid` written, `rfconnected`, `otauactive`,
   `networkopenduration`, `groupdelay` and deCONZ v2's other read and written keys; the
   ETag of `/config`, `/groups` and `/rules`; the `Gateway-Name` and `Gateway-Uuid`
   headers. What homebridge-deconz checks before anything, *built 2026-11-30*
   (`homebridge-plan.md` step 1):
   - The basic config, to a caller without a known API key (`http-plan.md` §7 step 7),
     with no `UTC` and no `whitelist`, which the plugin reads as a key it lost.
   - `devicename` in it and in `/config`: the radio's name from p4's setup (`RaspBee` for
     a UART). **Deviation**: always there, where deCONZ v2 leaves it out when its core has
     no name, as the plugin refuses a gateway without it.
   - `fwversion` in `/config` alone, as deCONZ v2's: the major in the third pair of digits,
     minor and patch in the first two, so 0.3.1 is `"0x03010000"`; `"0x00000000"` until the
     radio answers, or when its text names no phoscon-rcp version, which the plugin takes
     for "not ready" at every poll (the owner,
     2026-11-30: "yes 0x03010000 format is fine"). No platform field, where deCONZ v2's
     own firmware has one in the third pair (the owner, 2026-11-30: "let our firmware
     version not have platform field for now"). The numbers are parsed from the firmware's
     `NCP_VERSION` text, which phoscon_zbstack forwards as it is
     (`DSPINEL/1.0; AT86RF233; phoscon-rcp 0.3.1`), by a minimal parser of p4's (the owner,
     2026-11-30: "the firmware version text from zbstack is actually just forwarded from
     firmware itself, so we need to have a minimal parser to extract the version").
   - `bridgeid` the one kept in zll.db until the coordinator is known, as deCONZ v2's,
     `"0000000000000000"` when none is kept.
7. **Discovery.** `/description.xml` and SSDP on 239.255.255.250:1900, an actor of its
   own, built 2026-11-30 (`homebridge-plan.md` step 5); phoscon.de's internet discovery
   waits (§6.1). SSDP's answers
   carry `GWID.phoscon.de`, which homebridge-deconz keeps an answer by; `/description.xml`
   carries no `<deconz:info><httpsPort>` while p4 has no HTTPS listener, as the plugin
   turns to HTTPS when it has one.

## 2. Devices: DDF parity

- **Bundles.** `.ddb` files are not read: their signatures, `attr/ddf_policy` beyond its
  default, `ddf_hash`, `config.ini`'s `ddf-filter`, `POST /ddf/bundles` and
  `GET /ddf/descriptors`.
- **A DDF reloaded without a restart** (Q17, `plan.md` §4): open in design.
- **What the compiler skips**: an item's `values`, `numtostr` and `time` parses, time
  items, the clock in scripts (`new Date()` reads 0), `R.hasCluster`'s client side, and
  Latin-1 strings across the host (`status.md` §2).
- **Per-device C in deCONZ v2** that a DDF or a quirk takes over as each device asks, never
  C of p4's (the owner, 2026-12-02: "no device specif code in C code base"):
  thermostats and their weekly schedule (`/sensors/<id>/config/schedule`), a Door Lock
  "light"'s `PUT /lights/<id>/state` (`setDoorLockState`), fan control, Hue effects and
  gradients, the LIDL Xmas strip, Tuya's 15 s read throttle (`sensors-plan.md` §5,
  `ddf-quirks.md`). Window coverings and warning devices are served
  by generic commands (2026-11-30, `homebridge-plan.md` step 4), and a door lock's `lock`
  (2026-12-02, step 9), but the coverings' and sirens' own C is not:
  - Coverings whose DDF parses an inverted lift, `lumi.curtain.agl001`, Tuya's TS130F and
    Sunricher's "Motor Controller", are sent the lift as asked, so they move to the wrong
    position; a model's own `lift` command (`100 - Param.lift`) in its DDF or a quirk would
    put that right.
  - `lumi.curtain.acn002` serves no Window Covering (deCONZ v2 drives it by Analog and
    Multistate Output), so it is offered none of the commands and its calls are refused;
    whether `lumi.curtain` takes Window Covering commands is not known.
  - Legrand's quirks, `lift_inc`'s steps and the sirens' own options are left out.
- **A light without a DDF**, which deCONZ v2 makes from its descriptors.
- **The corpus measured**: how many of deCONZ v2's 484 DDFs a device of each runs end to end
  in the sim, as `unit.js_corpus` measures the engine.

## 3. The network

- **A network deCONZ v2 formed.** p4 keeps a deCONZ v2 installation's devices from its zll.db
  but forms a network of its own, so every device joins again (README). Taking the network
  over means p4 starting from the one deCONZ v2 formed: its channel, PAN ID, extended PAN ID,
  network key, the trust centre's link keys and outgoing frame counter, read before the stick
  is flashed with Phoscon RCP. Where p4 reads them from is §6 question 5.

  p4 already restores a network from the state it keeps itself (`plan.md` §5.1, the network
  prototype 3 left). No plan owns the takeover yet, and the bench may not try it, as it
  neither reflashes a stick nor imports (`AGENTS.local.md`).
- **OTA**: the image server (`std_otau2`): images from `--otau-img-path`, Image Block
  answers, `otauactive` and `otaustate`, OTA busy holding back polls and saves. p4
  answers every Query Next Image with no image.
- **Channel change** (`PUT /config` `zigbeechannel`) and `rfconnected`. Both need
  phoscon_zbstack's network update.
- **Touchlink**: scan, identify and reset (`/touchlink`). Needs interpan from
  phoscon_zbstack.
- **Green Power**: ZGPSwitch sensors, proxy commissioning, GPD keys. Needs Green Power
  from phoscon_zbstack.
- **A device's NWK frame counter forgotten** at its delete (`Zb_CoreForgetDevice`); the
  leave tried as deCONZ v2's 10 times; the `deleted` event (`delete-plan.md` §3).
- **Install codes** (`PUT /devices/<u>/installcode`).

Each phoscon_zbstack need goes to that project as the clause of the specification it
needs, and is entered in `status.md` §3.

## 4. The rest of the API

- **Backup**: `POST /config/export`, `/import` and `/reset`, `POST /api/fileupload`, and
  `deCONZ.tar.gz` served. It holds the network's state, so it sits behind authorisation
  (`http-plan.md` §8).
- Phoscon's files from `--http-root`, with the session hash they need, and phoscon.de's
  discovery (§6.1).
- `/capabilities`, `/info/timezones`,
  `/userparameter`,
  and webhooks with `http_client` (`rules-plan.md` §5).
- `POST /config/restartapp`: deCONZ v2 exits with 41 for its supervisor. p4 tears its
  runtime down as at SIGTERM, the store written, and starts it again in the same process
  from its setup on. The owner, 2026-11-30: "ideally this wouldn't depend on systemd doing
  this. code 41 is more a internal thing which we don't need. since we have state machines
  I think it should be "easy" to tear down the app and let it start fresh again?"
- `/devices`: `…/ddf`, `…/ddffull`, `…/ddf/reload` and `…/ddf/policy`.
- `GET /lights/<id>/data` and `/sensors/<id>/data`, from `zcl_values`.
- `PUT /config`'s `timezone` and `localtime`, which deCONZ v2 writes to the system clock.
- HTTPS (`--https-port`, `websocketport_wss`). The TLS layer is built; no listener uses it.
- API versions 2 and 3 and the `Accept: vnd.ddel` fields (`hidden`, `lightsequence`,
  `multideviceids`); deCONZ v2's client modes (Hue, Echo, iConnect), and Echo's repeated
  `POST /api`.
- `rules`: `gt` and `lt` of `state/localtime` (`http-parity.md` /rules).

## 5. The release itself

- **Platforms** (the owner, 2026-11-25: Linux, a RaspBee on its UART and Windows
  "before a public release"). Windows is a stub: `pl_win32.c`, `u_threads_ex_win32.c`,
  with no toolchain on the bench. Not run yet: an x86_64 Linux, a RaspBee II, and the
  web app's suite on the Pi.
- **Measured against deCONZ v2**: the compat recordings of `http-plan.md` §7 step 7 need
  deCONZ v2 on the stick, a switch-over the owner schedules; and Home Assistant's
  deCONZ integration run against p4 on the bench (`homeassistant-plan.md` step 1).
- **Robustness**: the `integration.net_actor` failure not reproduced; fuzz corpora kept
  and a libFuzzer run on Linux; the queues polled where they could wait (R1).
- **CI**: the tree has no remote yet, and its one workflow publishes the site. Nothing builds
  the tree and runs the suites and audits in the plain, `address` and `thread` builds on a
  push, nor libFuzzer, which needs Linux or Homebrew's llvm.
- **The actor service made public**: it is vendored from the local branch `feature/deconz-p4`,
  not pushed upstream, which holds R8's fix; R1, R4, R5 and R7 are still to be made there
  (`status.md` §3).
- **Packaging**: a version, a build per platform, a Debian package and a systemd unit for
  the Pi, the documentation site published (`docs-plan.md`), and a page of where p4
  differs from deCONZ v2 for a user coming from it.
- **The bench in the tracked tree**: a host's name (`status.md`, `architecture.md`), a
  stick's serial (`unit.net_rcp`) and the bench's PAN (`unit.net_state_db`, `unit.rest_config`,
  `unit.stats_json`, `unit.zdp_codec`, the web app's preview), kept or made generic as §6
  question 6 decides.

**Out of scope**, as p4 has no place for them: the stick's firmware update (GCFFlasher),
`/config/wifi` and `/config/homebridge` (the Phoscon gateway image's), `/gateways` (compiled out
in deCONZ v2), the Qt GUI and its DDF editor, and `POST /config/update`, `/restart` and
`/shutdown` of the host.

## 6. Questions for the owner

1. **The Phoscon App.** p4 serves its own page where deCONZ v2 serves Phoscon's files from
   `--http-root`. The owner, 2026-11-29: "The release will just contain our webapp not
   phoscon app for now", so what only Phoscon's app uses, its session hash, the `vnd.ddel`
   fields, `/userparameter` and phoscon.de's discovery, waits in §4. `--http-root` serves
   p4's own web app or the user's (`webapp-plan.md` §4).
Questions 2 to 4 decided 2026-11-29 at the owner's word, "please judge and decide on your
own":

2. **What blocks the release**: none of OTA, Touchlink, Green Power, backup and alarm
   systems. A tech demo is judged by the lights and remotes a client drives (§1); a deCONZ v2
   installation's backup is its zll.db, which p4 takes as it is. OTA and backup come first
   after it, as §7 has them.
3. **The size of network**: 150 devices, a deCONZ v2 installation's size that §1.4 names. The
   model and devices take 4.4 MiB for 64 today and would take some 10 MiB for 150, about
   58 MiB in all: within `coding-rules.md` §4's ceiling of 64, above its aim of 32, the
   DDF arena's 32 MiB the place to win it back. A target until §1.4's sizing and the day
   on the full bench confirm it. The owner, 2026-11-30: the arena becomes 8 MiB, a DDF
   compiled when a device needs it (`ddf-load-plan.md`), about 34 MiB in all; built the same
   day.
4. **The platforms and packages**: the platforms are the owner's of 2026-11-25, Linux
   (x86_64 and the Pi with a RaspBee on its UART) and Windows, macOS beside them as G3's
   first tier. Every one is released as source that builds and runs there; a Debian
   package for the Pi and x86_64 is the one binary, as deCONZ v2's users install it so.

Open:

5. **A network deCONZ v2 formed** (§3). Where does p4 take its channel, PAN ID, extended PAN
   ID, network key, trust centre link keys and frame counter from, before Phoscon RCP replaces
   deCONZ v2's firmware on the stick? And is taking it over a condition of the release, as G4
   reads?
6. **The bench in the tracked tree** (§5). Are the bench's host name, stick serial and PAN
   kept in the public tree, or made generic?
7. **The tree's history.** Files taken out of the tree stay in its git history: the graphics
   plan, with the owner's own measures of their home, until 2026-12-07. Is the public tree a
   fresh history, or a filtered one?

## 7. Order

Proposed, each step green in the three builds with its parity rows:

1. §1.1 a group's colour, §1.2 switches, §1.3 a device's items: Home Assistant's lights and
   remotes whole.
2. §1.4 size and a day on the full bench; §3's network deCONZ v2 formed, if §6 question 5
   makes it a condition of the release.
3. §1.5 keys, §1.6 `/config`, §1.7 discovery.
4. §2's bundles and reload; OTA; backup.
5. What question 2 puts before the release from §3 and §4; the rest after it.
6. §5: platforms, the recordings against deCONZ v2, packaging.

What homebridge-deconz needs of §1, §2 and §4, and the order it is built in, is
`homebridge-plan.md`'s; what Home Assistant's deCONZ integration needs, `homeassistant-plan.md`'s.
