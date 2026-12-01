# Model

## Overview

The model holds what p4 knows about the devices on its network: the devices themselves, the resources (sub-devices) their DDF gives them, and the items of those resources with their values. It keeps all of this in zll.db, in the tables of deCONZ v2, the older program p4 replaces, so each program can read what the other wrote.

![Two bands, the core queue above and the store thread below, with zll.db under them. In the core queue three neighbours sit in a row: the core actor, the device layer and the REST API. The device layer fills the model's tables and sends its events to the core actor through the model's sink. The REST API only reads the tables. The tables are highlighted, with three helpers under them: an item's value, config/group's groups and uniqueids. Beside the tables, model_restore turns them into copies and back when the core actor asks. The copies cross down to the store thread, where model_keep alone reads and writes zll.db. deCONZ v2 reads and writes the same file.](../images/model-overview.png)

The model has no thread or timer of its own and decides nothing. Every change to a device comes from the device layer, and so do the model's events.

## Parts

**model** holds the tables of devices, resources and items. It also holds the item definitions, which say what an item name means: its type, its range, and whether the REST API shows it. A device gets all its resources at once, from its DDF, when the device layer has matched one.

**model_item** is one item's value and the rules for setting it. Every value passes these rules, whoever sets it: a DDF script, a REST request, or a row read back from zll.db. The same part writes a value as text, for the log and for zll.db.

**model_group** works out the groups for a device's config/group item. It gives them the same ids deCONZ v2 does, so a device keeps its groups under both programs. The device layer binds the device to them.

**model_rest_id** gives each light and each sensor deCONZ v2's id, the one in `/lights/<id>` and `/sensors/<id>`. A light or sensor deCONZ v2 knows keeps the id in its row. A new one gets an id drawn as deCONZ v2 draws it, and a row of its own, so it keeps its id under both programs.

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

Devices, resources and items live in fixed pools. Each device's resources and items sit in one run each, right after those of the device before it.

![A row of device slots at the top: A, B, C, a free slot and D. Below it are four strips laid out the same way. Each device points to the start of its run in the resource pool. Under the resource pool, the device layer's array has the same runs in the same places. The item pool and the device layer's array of item state below it are laid out the same way. B's runs are highlighted as released. An arrow shows every later run moving down over them, in all four rows.](../images/model-tables.png)

Resources and items stay packed, so they move whenever a device before them in the pool is released. The device layer's state moves with them and keeps the same index.

### One gate for every value

A value reaches an item only through model_item, which checks it against the item's type and range. The figure shows the three setters and the three answers they can get.

![Three setters on the left, a DDF script through the device layer, a REST request through CoreActor_SetItem, and a kept row from zll.db at the start, all lead into model_item, highlighted, which checks the value against its type and range. Three answers fan out on the right: MODEL_ITEM_REFUSED, not of its type or out of its range, which a script sees as a TypeError, a client as an error and the start as a row left out; MODEL_ITEM_SET, the same value again, told to the core actor as MODEL_EVENT_ITEM_SET; and MODEL_ITEM_CHANGED, another value, told as MODEL_EVENT_ITEM_CHANGED. A note says a kept row only sets the value, with no event. Below, three values: state/on true when it was false is CHANGED, true again is SET, a kept bri of "abc" is REFUSED.](../images/model-item.png)

### Ids

p4 makes its ids as deCONZ v2 does, so a device keeps them under both programs. A uniqueid is built from the device's IEEE address.

![Three character strips. A device's uniqueid is its mac, 23 characters of the IEEE address in lower case. A sub-device's is the same mac, then -01 for the endpoint and -0702 for the cluster, which is there only when the DDF states one. A group's is the mac of the device it was made for, then -1 for config/group's entry, from the second entry on; the first is the mac alone. The mac is highlighted in all three. A note says ModelUid_DeviceOf reads the device back from any of them.](../images/model-uid.png)

Some of deCONZ v2's rows hold a uniqueid in upper case. p4 reads either case and writes lower case.

A light or a sensor also has a REST id, the number in its path. The figure shows how a new one draws its id.

![Two rows of ids 1 to 12, the same ones held in both, a gap at 4 and at 7 and 8. A new light takes the lowest id no row holds, filling the gap at 4; a new sensor takes the first free id above the largest held below 1000, 10, and leaves its gaps unfilled, as deCONZ v2 does. A deleted row's id counts as held, and a new id is written in a row of its own, so deCONZ v2 finds it too.](../images/model-rest-ids.png)

A new light or sensor never gets an id of 1024 or more.

A device's config/group item lists the groups it belongs to, as its DDF gives them. The figure shows how its entries become groups.

![config/group as the DDF gives it, "auto", "auto", "null", on the left; the groups in the middle; the list as zll.db keeps it on the right. Each "auto" becomes the group whose uniqueid is the device's mac, or the mac and its entry's number from the second entry on, made at the first id free from 20000, here 20001 and 20002; "null" is left alone. In every later run, in p4 or deCONZ v2, the group is found again by its uniqueid, so the device keeps its group ids.](../images/model-group.png)

An entry can also be an id instead of "auto". The id names the group, and the group is made at that id if it doesn't exist.

### Keeping

At the start, the devices kept in zll.db are read back into the tables. While p4 runs, the core actor saves a device whenever the device layer's events say something about it changed. Before it stops, it writes whatever is still due.

![Two rows between zll.db on the left and the tables on the right. On the left is a store-thread band, in the middle a core-queue band, and between them the two highlighted copies. The top row runs at the start, from zll.db to the tables. model_keep reads deCONZ v2's rows into one copy holding every kept device. The device layer adds and matches each device, and model_restore gives the items their values back. The bottom row runs the other way, while p4 runs and at the stop. model_restore picks what is due, and the core actor lends it to the store one device at a time. model_keep writes it to zll.db as deCONZ v2 would.](../images/model-keep.png)

The tables never leave the core thread. Only the two copies cross to the store thread.

zll.db holds the tables of several actors, not only the model's.

![zll.db's tables grouped by the one writer each has: the core actor's saves, through model_keep, write deCONZ v2's device, REST and alarm tables; network 0 writes its own net_ tables; the REST actor writes auth. All of them go through the store into the one file. Three of the network's tables are highlighted: model_keep reads them too, but only their IEEE addresses, never a key.](../images/model-zlldb.png)

Every table has one writer, so no two actors write the same row.

The store writes the jobs of every actor, and a save from the model is one job among them. It writes all the jobs of one wake in a single transaction, each job in a savepoint of its own.

![On the left, three jobs lent to the store in order: the model's save of a device, network 0's state and the REST actor's new API key. In the store thread's band, for one wake, BEGIN IMMEDIATE, then a SAVEPOINT for each job: the first writes and releases, the second, outlined red, fails and ROLLBACK TO job takes back its writes alone, the third writes and releases; then COMMIT, highlighted. Only after it do the answers go out on the right, STORE_M_JOB_DONE to each lender: DC_OK, an error, DC_OK. A note says a commit that fails answers every job DC_ERR_IO, so DC_OK means written.](../images/store-batch.png)

A job that fails takes back only its own writes. The others are still committed.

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
