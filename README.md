# deCONZ prototype 4

A new deCONZ, written from scratch in C99: one headless application, no Qt,
cross-platform, on the Phoscon Zigbee stack and Phoscon RCP sticks, compatible with
legacy deCONZ's REST API, WebSocket and DDFs. Prototype 4 is the first of the
prototypes that lead there; `docs/plan.md` holds the goals, the decisions and the
milestones.

## Build and test

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
./build/deconz --appdata=/tmp/p4 --dev=none     # runs until SIGINT or SIGTERM
```

Without options `deconz` takes legacy deCONZ's data directory and the first ConBee
attached (`deconz --help`), as an installation would; it must not run beside legacy
deCONZ on the same stick or database.

Sanitizer builds and fuzzing are in `docs/internals/testing.md` §1.

## Layout

| Path | Holds |
| --- | --- |
| `src/base/` | status codes, byte primitives, the arena |
| `src/platform/` | the only code that calls the operating system |
| `src/log/` | the process log |
| `src/runtime/` | the actor runtime and the timer actor |
| `src/app/` | the supervisor, the lifecycle protocol, `main.c` |
| `vendor/` | the owner's u_* libraries and the actor service, pinned in `vendor/MANIFEST` |
| `test/` | the suites, by level: `unit/`, `integration/`, `fuzz/`, `audit/` |
| `docs/` | the plan and the status; `docs/internals/` for changing the code |

## Documentation

| Document | Read it to |
| --- | --- |
| `docs/plan.md` | know the goals, the decisions and what each milestone builds |
| `docs/status.md` | know what works, what does not, and what the vendored libraries lack |
| `docs/internals/architecture.md` | find where something happens and where a new part goes |
| `docs/internals/coding-rules.md` | write code the audits and a review accept |
| `docs/internals/testing.md` | run the suites and add one in the right place |

## License

BSD 3-Clause, `LICENSE.txt`.
