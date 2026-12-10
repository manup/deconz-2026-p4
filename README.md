# deCONZ p4

deCONZ p4 is a prototype of a new deCONZ, the Zigbee gateway. It is one C program that runs the Zigbee network itself and serves a REST API and a web app on one port.

![Four rows, read top-down. At the top, a browser and a REST client talk HTTP to the deconz process on one port. The process is highlighted and holds three parts: the web app and REST API, the devices, and the Zigbee network. Beside it, it reads the DDFs and reads and writes zll.db. Below it, over Spinel on USB or a UART, is the ConBee or RaspBee running Phoscon RCP firmware, which is only the radio. At the bottom, it reaches the Zigbee devices over 802.15.4. Everything Zigbee happens in the one process on the host.](docs/images/readme-overview.png)

DDFs are deCONZ v2's device description files. They tell the program how to read and drive each kind of device. `zll.db` is deCONZ v2's database.

p4 uses the same files as deCONZ v2 but splits the work differently. In deCONZ v2 the stick's firmware runs the Zigbee network. In p4 the program runs the network itself, and the stick is only the radio.

![Two stacks side by side. On the left, deCONZ v2: on the host, deCONZ with the REST API, the devices and the GUI, and the stick's driver, which talks over a serial protocol to a ConBee or RaspBee whose firmware runs the Zigbee network, highlighted. On the right, p4: on the host, the deconz process with the REST API, the web app and the devices, and the Zigbee network itself, highlighted, its own stack in the process; it talks Spinel over USB or a UART to a ConBee or RaspBee running Phoscon RCP, which is only the radio. Both reach the Zigbee devices over 802.15.4, and between them sit what both use: the same zll.db and the same DDFs. A note says a network deCONZ v2 formed is not taken over, so devices are paired again.](docs/images/readme-compare.png)

## Supported

- **Radio**: a ConBee or RaspBee running Phoscon RCP firmware instead of the firmware deCONZ v2 uses. Tested on a ConBee II with Phoscon RCP 0.3.1, and a RaspBee I on a Raspberry Pi 5 (`--dev=/dev/ttyAMA0 --baudrate=57600`).
- **Host**: macOS, and Linux on a Raspberry Pi 5 (Debian 13, aarch64).
- **To build**: CMake 3.16 or newer, a C99 compiler, Python 3.

## Custom web app

The provided web app should be seen as an example.

It shows the main features, like network map, device joining and maintenance, floor plans and programmable animated graphics. The main idea here is that you create your own web app in whatever style and complexity you like. With the help of a coding agent you can make the interface of your dreams in less than 2 hours. Point deCONZ via `--http-root=<path>` to your custom static web app and it will be served by the internal HTTP server.

[Make your own web app](docs/guides/custom-webapp.md) says where its files go, what p4 serves of them and which calls the app can make.

## Get started

Flash the stick with [Phoscon RCP](https://github.com/dresden-elektronik/phoscon-rcp) first. Its README says how.

There is no published build yet, so build it:

```sh
cmake -B build
cmake --build build
```

Run it with a directory of DDFs, such as `devices/` from [deconz-rest-plugin](https://github.com/dresden-elektronik/deconz-rest-plugin), and joining open for two minutes:

```sh
./build/deconz --ddf-root=<dir> --http-root=webapp --permit-join=120
```

It finds a ConBee by itself. Open http://localhost:8080 to see it running: `--http-root` names the web app's directory, the tree's `webapp/` until p4 is installed.

It keeps its data where deCONZ v2 does, so it writes its devices into an installed deCONZ v2's `zll.db`. Quit deCONZ v2 first, or keep the data apart with `--appdata=<dir>`. `./build/deconz --help` lists every option.

## Use it

**Make an API key.** The REST API and the web app's controls need an API key. Make one from the same machine:

```sh
curl -X POST -d '{"devicetype":"my-script"}' http://localhost:8080/api
# [{"success":{"username":"<apikey>"}}]
```

**Use the web app.** The page at http://localhost:8080 shows the network, the Zigbee traffic, and every device with its latest values. Paste the API key into it to open joining and to switch lights, dim them and set their colour temperature.

**Join devices.** Joining is closed by default. Open it with `--permit-join` at the start, with the web app's Joining button, or through the REST API. It opens for up to 254 seconds at a time, and 0 closes it:

```sh
curl -X PUT -d '{"permitjoin":120}' http://localhost:8080/api/<apikey>/config
```

**Drive devices.** List the devices, ask a sub-device which commands it takes, then send it some. The commands calls are new to p4 and still a draft:

```sh
curl http://localhost:8080/api/<apikey>/devices
curl http://localhost:8080/api/<apikey>/devices/<uniqueid>/subdevices/<sub-uniqueid>/commands
curl -X POST -d '[{"command":"bri","params":{"bri":128}}]' \
     http://localhost:8080/api/<apikey>/devices/<uniqueid>/subdevices/<sub-uniqueid>/commands
```

## Development

None of the tests needs a radio. With the build from Get started, run the fast unit tests, then everything:

```sh
cd build
ctest -L unit
ctest --output-on-failure
```

The other labels are `sim` (the network against simulated devices), `integration` (the running process), `fuzz`, `audit` and `webapp` (needs Node).

- **Sanitizers:** configure a second build with `-DDECONZ_SANITIZE=address` or `-DDECONZ_SANITIZE=thread`.
- **Fuzzing:** `-DDECONZ_FUZZ=ON` builds libFuzzer targets and needs LLVM's own clang, not Apple's. Without it, the fuzz tests replay their saved inputs.
- **Memory configuration:** `-DDECONZ_SYSTEM_RAM_MB=<n>` builds the sizes for a system of 32, 64 or 96 MB of RAM, 64 when not set ([Memory](docs/concepts/memory.md)).
- **Web app:** `python3 -I test/tools/webapp_preview.py` serves the page with made-up devices on http://127.0.0.1:3701, without a build. Its controls work with the API key `PREVIEWKEY01`.

## Status

An early prototype, version 0.1.0. The REST API serves API keys, `/devices`, joining, `/lights`, `/sensors`, `/groups` with their scenes, schedules, rules, resource links, the alarm system and deCONZ v2's event stream, each in part. [REST API coverage](docs/rest-api.md) says which calls. It forms a network of its own and doesn't take over one that deCONZ v2 formed, so devices have to be paired again.

## Documentation

- [Architecture](docs/architecture.md): how the program is built, with a page per module
- [Zigbee flow](docs/flows/zigbee.md): a Zigbee frame's way in and out
- [APS requests](docs/concepts/aps.md): how frames to devices are sent, confirmed and held back
- [Memory](docs/concepts/memory.md): every byte reserved at the start, each thread with its own share
- [REST API coverage](docs/rest-api.md): which of deCONZ v2's calls p4 serves, and which not yet
- [Devices API](docs/api/devices.md): `/devices` and sending commands
- [Lights API](docs/api/lights.md): `/lights`, reading and switching lights
- [Config API](docs/api/config.md): `/config`, opening and closing joining
- [Plan](docs/internal/plan.md), [status](docs/internal/status.md), [coding rules](docs/internal/coding-rules.md), [testing](docs/internal/testing.md): for working on the code

## Contributing

deCONZ p4 is open source, but as a prototype it takes no contributions.

## License

BSD 3-Clause, see [LICENSE.txt](LICENSE.txt). The code under `vendor/` keeps its own licenses.
