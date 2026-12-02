# DDF fixtures

Copies of legacy deCONZ's DDFs, unchanged, from `src/plugins/de_web/devices/` at
deCONZ commit d35ca41c35b50fef17766b0335b6978dc21815e8, for `unit.ddf_scan` (`docs/internal/testing.md`): the bench's
plug and GU10 bulb, the Xiaomi temperature sensor, the SNZB-03 pair that only a
matchexpr tells apart, a Draft, the constants they name, and nine generic items the plug's DDF takes
its datatypes and functions from (`generic/items/`): those of its On/Off, power and consumption items
and of the Basic attributes its interview reads, so that `sim.model` runs their scripts.

Added from the de_web repository at ebb7216d7d254195d72eb2ad4a342ec791374af9, unchanged:
IKEA's RODRET dimmer (`ikea/rodret_dimmer.json`), whose On/Off and Level bindings are
groupcast to its `config/group`, and the generic `config/group` and `config/battery` items
it takes, so that `sim.model` binds a device to a group.

Added from the same de_web commit, unchanged: the bench's older Xiaomi sensor
(`xiaomi/xiaomi_wsdcgq01lm_temp_hum_sensor.json`), the `xiaomi_battery.js` both Xiaomi DDFs
name, and the generic `config/offset`, `state/temperature`, `state/humidity` and their
`_bis` items, so that `sim.model` takes both sensors' special reports (`xiaomi:special`).

Added from p4's own item files (`devices/generic/items/`, item-definitions.md §4), which
give each its `format` and `stamp`: `attr/lastseen`, `attr/lastannounced` and
`state/lastupdated`, so that `sim.model` stamps the plug's.

Added from the de_web repository at 6c3eb015f8edaaaa8c7ad0d36cb7249a6eb66c27, unchanged:
Heimgard's door lock SPL smart (`wattle/hc-slm-1_doorlock.json`), whose `config/lock` is
parsed from Lock State and written by no function, and the generic `config/lock`,
`state/lockstate` and `state/open` items it takes, so that `sim.model` locks and unlocks a
door lock by the commands `lock` and `unlock`.

Added from the de_web repository at 6c3eb015f8edaaaa8c7ad0d36cb7249a6eb66c27, unchanged: Nedis'
ZBSM10WT motion sensor (`nedis/nedis_zbsm10wt_motion_sensor.json`), which keeps `config/duration`
and writes none of it; with p4's own `state/presence` and `config/duration` items, so that
`sim.model` sets its presence back to false after the duration. `state/humidity` replaced by p4's
own, which gives its range, so that an offset holds the humidity within it.
