# Model

## Overview

The model holds what p4 knows about the devices on its network: the devices themselves, the resources (sub-devices) their DDF gives them, and the items of those resources with their values. It keeps all of this in zll.db, in the tables of deCONZ v2, the older program p4 replaces, so each program can read what the other wrote.

![Two bands, the core queue above and the store thread below, with zll.db under them. In the core queue three neighbours sit in a row: the core actor, the device layer and the REST API. The device layer fills the model's tables and sends its events to the core actor through the model's sink. The REST API only reads the tables. The tables are highlighted, with three helpers under them: an item's value, config/group's groups and uniqueids. Beside the tables, model_restore turns them into copies and back when the core actor asks. The copies cross down to the store thread, where model_keep alone reads and writes zll.db. deCONZ v2 reads and writes the same file.](../images/model-overview.png)

The model has no thread or timer of its own and decides nothing. Every change to a device comes from the device layer, and so do the model's events.

## Parts

**model** holds the tables of devices, resources and items. It also holds the item definitions, which say what an item name means: its type, its range, and whether the REST API shows it. A device gets all its resources at once, from its DDF, when the device layer has matched one.

**model_item** is one item's value and the rules of its type for setting it, and writes the value as text for the log and for zll.db.

**model_group** works out the groups for a device's config/group item, as deCONZ v2 does; the device layer binds the device to them.

**model_rest_id** gives each light and each sensor deCONZ v2's id, the one in `/lights/<id>` and `/sensors/<id>`: its row's, or a new one drawn as deCONZ v2 draws it.

**model_virtual** holds the sensors of no device: the virtual sensors a client makes and the gateway's Daylight sensor, each with the items of its type's resource file.

**model_resourcelink** holds the REST API's resource links: each one's id and its JSON, as deCONZ v2's resourcelinks table keeps it. A deleted link's id is not given again until the next start, and neither is the id of any row zll.db holds. A build sets how many links it keeps with `DECONZ_RESOURCELINKS_MAX`, 100 by default.

**model_neighbor** holds the routers' and the coordinator's neighbour tables, as their last read gave them: in memory only, each replaced whole.

**model_uid** makes and reads deCONZ v2's uniqueids.

**model_restore** connects the tables to zll.db. When a device's resources are made, it puts their kept values back into the items. When the core actor asks, it copies out what is due to be written: the device's own rows, and the items that changed since they were last kept.

**model_keep** reads and writes zll.db in deCONZ v2's format. It runs on the store's thread, so it only ever sees copies, never the tables.

## Interface

The REST API only reads the model. A request that changes a device goes through the device layer.

## How it works

### The tables

![A row of device slots at the top: A, B, C, a free slot and D. Below it are four strips laid out the same way. Each device points to the start of its run in the resource pool. Under the resource pool, the device layer's array has the same runs in the same places. The item pool and the device layer's array of item state below it are laid out the same way. B's runs are highlighted as released. An arrow shows every later run moving down over them, in all four rows.](../images/model-tables.png)

Resources and items stay packed, so they move whenever a device before them in the pool is released. The device layer's state moves with them and keeps the same index.

### One gate for every value

![Three setters on the left, a DDF script through the device layer, a REST request through CoreActor_SetItem, and a kept row from zll.db at the start, all lead into model_item, highlighted, which checks the value against its type and range. Three answers fan out on the right: MODEL_ITEM_REFUSED, not of its type or out of its range, which a script sees as a TypeError, a client as an error and the start as a row left out; MODEL_ITEM_SET, the same value again, told to the core actor as MODEL_EVENT_ITEM_SET; and MODEL_ITEM_CHANGED, another value, told as MODEL_EVENT_ITEM_CHANGED. A note says a kept row only sets the value, with no event. Below, three values: state/on true when it was false is CHANGED, true again is SET, a kept bri of "abc" is REFUSED; on the site each runs through the gate in turn.](../images/model-item.png)

### Ids

![Three character strips. A device's uniqueid is its mac, 23 characters of the IEEE address in lower case. A sub-device's is the same mac, then -01 for the endpoint and -0702 for the cluster, which is there only when the DDF states one. A group's is the mac of the device it was made for, then -1 for config/group's entry, from the second entry on; the first is the mac alone. The mac is highlighted in all three. A note says ModelUid_DeviceOf reads the device back from any of them.](../images/model-uid.png)

![Two rows of ids 1 to 12, the same ids held by rows in both: 1, 2, 3, 5, 6 and 9, a deleted row's counted too. For /lights, MODEL_REST_ID_LOWEST_FREE draws 4, the lowest from 1 that no row holds, highlighted. For /sensors, MODEL_REST_ID_AFTER_LARGEST starts at 9, the largest held below 1000, and draws 10, highlighted, leaving 4, 7 and 8 unused. On the site each draw walks from where it starts to its id. A note says a new id is written in a row of its own, and a kept 1000, deCONZ v2's old Daylight sensor, starts no draw.](../images/model-rest-ids.png)

![Left below, config/group as the DDF gives it: "auto", "auto", "null". In the middle, the groups: 20000 already another device's, then 20001 with the uniqueid of the device's mac and 20002 with the mac and -1, both highlighted as made for the device. Arrows take entry 0 to 20001 and entry 1 to 20002, and on to config/group as zll.db keeps it at the top right: 20001, 20002, "null"; "null" is left alone. A note says that in every later run, in p4 or deCONZ v2, a group of that uniqueid is found again, so the device keeps its ids.](../images/model-group.png)

### Keeping

![Two rows between zll.db on the left and the tables on the right. On the left is a store-thread band, in the middle a core-queue band, and between them the two highlighted copies. The top row runs at the start, from zll.db to the tables. model_keep reads deCONZ v2's rows into one copy holding every kept device. The device layer adds and matches each device, and model_restore gives the items their values back. The bottom row runs the other way, while p4 runs and at the stop. model_restore picks what is due, and the core actor lends it to the store one device at a time. model_keep writes it to zll.db as deCONZ v2 would.](../images/model-keep.png)

While p4 runs, the core actor saves a device whenever the device layer's events say something about it changed. Before it stops, it writes whatever is still due.

![Two columns of zll.db's tables by writer. The core actor's saves, written by model_keep into deCONZ v2's tables: a device's devices, device_descriptors, sub_devices, resource_items, dev_resource_items, zcl_values and device_gui; the REST API's nodes, sensors, groups, scenes, rules, schedules and resourcelinks; the alarm system's alarm_systems, alarm_systems_devices, alarm_systems_ritems and secrets; config2 read only. Network 0's own tables, written by net_state_db.c: net_network, net_key, net_window, net_keypair and net_child, three of them highlighted because model_keep reads them too, their IEEE addresses only, never a key column. The REST actor's auth. All of them reach the file through the store, the one connection, and the file is deCONZ v2's zll.db, extended and never migrated.](../images/model-zlldb.png)

![On the left, three jobs lent to the store in order: the model's save of a device, network 0's state and the REST actor's new API key. In the store thread's band, for one wake, BEGIN IMMEDIATE, then a SAVEPOINT for each job: the first writes and releases, the second, outlined red, fails and ROLLBACK TO job takes back its writes alone, the third writes and releases; then COMMIT, highlighted. Only after it do the answers go out on the right, STORE_M_JOB_DONE to each lender: DC_OK, an error, DC_OK. A note says a commit that fails answers every job DC_ERR_IO, so DC_OK means written. On the site the jobs run in turn, then the commit, then the three answers together.](../images/store-batch.png)

## Rules

- zll.db is deCONZ v2's file as much as p4's. model_keep extends it and never migrates it, so users can switch between the two programs without re-pairing their devices.
- Code that sets an item from the device must also mark it due and tell the sink, as the device layer's frame parsing does. Setting the value alone neither keeps nor logs the change.
- Hold a device by its slot. Don't keep a pointer to a resource or item across a call that can release a device.
- No key passes through the model. model_keep reads only IEEE addresses from the network's tables, never a key column.

## Testing

```sh
cd build
ctest -R model        # the model's suites, and the device layer's suites that use it
ctest -R core_actor   # a device kept in one run and read back in the next
```

## Related docs

- [Architecture](../architecture.md): where the model sits among the layers.
- [device](device.md): the layer that sets the tables.
- [ddf](ddf.md): the descriptions a device's resources and items come from.
