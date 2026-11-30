# Model

## Overview

The model holds what p4 knows about the devices on its network: the devices themselves, the resources (sub-devices) their DDF gives them, and the items of those resources with their values. It keeps all of this in zll.db, in the tables of deCONZ v2, the older program p4 replaces, so each program can read what the other wrote.

![Two bands, the core queue above and the store thread below, with zll.db under them. In the core queue three neighbours sit in a row: the core actor, the device layer and the REST API. The device layer fills the model's tables and sends its events to the core actor through the model's sink. The REST API only reads the tables. The tables are highlighted, with three helpers under them: an item's value, config/group's groups and uniqueids. Beside the tables, model_restore turns them into copies and back when the core actor asks. The copies cross down to the store thread, where model_keep alone reads and writes zll.db. deCONZ v2 reads and writes the same file.](../images/model-overview.png)

The model has no thread or timer of its own and decides nothing. Every change to a device comes from the device layer, and so do the model's events.

## Parts

**model** holds the tables of devices, resources and items. It also holds the item definitions, which say what an item name means: its type, its range, and whether the REST API shows it. A device gets all its resources at once, from its DDF, when the device layer has matched one.

**model_item** is one item's value and the rules for setting it. Every value passes these rules, whoever sets it: a DDF script, a REST request, or a row read back from zll.db. The same part writes a value as text, for the log and for zll.db.

**model_group** works out the groups for a device's config/group item. It gives them the same ids deCONZ v2 does, so a device keeps its groups under both programs. The device layer binds the device to them.

**model_rest_id** gives each light and each sensor deCONZ v2's id, the one in `/lights/<id>` and `/sensors/<id>`: the id in deCONZ v2's table, or for a new one an id drawn as deCONZ v2 draws it. It writes a new one's row, so each keeps its id under both programs.

**model_virtual** holds the sensors of no device: the virtual sensors a client makes and the gateway's Daylight sensor, each with the items of its type's resource file.

**model_resourcelink** holds the REST API's resource links: each one's id and its JSON, as deCONZ v2's resourcelinks table keeps it. A deleted link's id is not given again until the next start, and neither is the id of any row zll.db holds. A build sets how many links it keeps with `DECONZ_RESOURCELINKS_MAX`, 100 by default.

**model_neighbor** holds the routers' and the coordinator's neighbour tables, as their last read gave them: in memory only, each replaced whole.

**model_uid** makes and reads deCONZ v2's uniqueids, the ids zll.db and the REST API use for devices, resources and groups.

**model_restore** connects the tables to zll.db. When a device's resources are made, it puts their kept values back into the items. When the core actor asks, it copies out what is due to be written: the device's own rows, and the items that changed since they were last kept.

**model_keep** reads and writes zll.db in deCONZ v2's format. It runs on the store's thread, so it only ever sees copies, never the tables.

## Interface

The REST API only reads the model. A request that changes a device goes through the device layer.

## How it works

### The tables

![A row of device slots at the top: A, B, C, a free slot and D. Below it are four strips laid out the same way. Each device points to the start of its run in the resource pool. Under the resource pool, the device layer's array has the same runs in the same places. The item pool and the device layer's array of item state below it are laid out the same way. B's runs are highlighted as released. An arrow shows every later run moving down over them, in all four rows.](../images/model-tables.png)

Resources and items stay packed, so they move whenever a device before them in the pool is released. The device layer's state moves with them and keeps the same index.

### Keeping

![Two rows between zll.db on the left and the tables on the right. On the left is a store-thread band, in the middle a core-queue band, and between them the two highlighted copies. The top row runs at the start, from zll.db to the tables. model_keep reads deCONZ v2's rows into one copy holding every kept device. The device layer adds and matches each device, and model_restore gives the items their values back. The bottom row runs the other way, while p4 runs and at the stop. model_restore picks what is due, and the core actor lends it to the store one device at a time. model_keep writes it to zll.db as deCONZ v2 would.](../images/model-keep.png)

While p4 runs, the core actor saves a device whenever the device layer's events say something about it changed. Before it stops, it writes whatever is still due.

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
