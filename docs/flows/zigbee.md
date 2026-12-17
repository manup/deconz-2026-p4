# Zigbee frames, in and out

This doc follows a Zigbee frame, ZCL or ZDP, through deCONZ p4 in both directions.

## Overview

![Two rows between the RCP on the left and a REST client on the right, with two thread bands between them. On the top row a frame comes in from the RCP, passes phoscon_zbstack and zigbee on the network thread, crosses as a zigbee message, and ends on the core thread, where the device layer finds its device and the model's items are set. On the bottom row a frame goes out the same way back: a REST client's command reaches rest and the device layer on the core thread, crosses as a zigbee message, and goes through zigbee and the stack to the RCP. The zigbee messages between the two bands are highlighted, because they are the only way across.](../images/zigbee-overview.png)

The network thread runs the stack and talks to the radio, but knows nothing about devices. Only the core thread knows them.

## Where each primitive is

The specification's primitives and frames, and the code that makes, sends and takes each.

| Primitive | Made by | Sent or handled in | Its confirm or answer taken by |
| --- | --- | --- | --- |
| APSDE-DATA.request | `Apsde_ZdpUnicast`, `Apsde_ZclUnicast`, `Apsde_ZclGroupcast` | `Apsde_DataRequest`, then `ZIGBEE_M_APS_DATA_REQUEST` to `Zigbee_ApsDataRequest`, then `Zb_StackApsRequest` | `Apsde_OnConfirm`, which names the owner |
| APSDE-DATA.confirm | the stack's `ZB_EVENT_SENT` | `zigbeeOnApsDataConfirm`, then `ZIGBEE_M_APS_DATA_CONFIRM` to `Core_OnConfirm` | its owner: `Device_OnConfirm` or `ZdpMgmtLqi_OnConfirm` |
| APSDE-DATA.indication | the stack's `ZB_EVENT_DATA` | `zigbeeOnApsDataIndication`, then `ZIGBEE_M_APS_DATA_INDICATION` to `Core_OnIndication`, then `Apsde_OnIndication`, which reads its ZCL header once | each receiver in turn: `ZdpMgmtLqi_OnIndication`, `Device_OnIndication`, `Group_OnIndication`, `ZclServer_OnIndication` |
| Device_annce | the stack's `ZB_EVENT_DEVICE_JOINED` | `zigbeeOnDeviceAnnce`, then `ZIGBEE_M_DEVICE_ANNCE` to `Core_OnDeviceAnnce` | `Device_OnDeviceAnnce` |
| Node_Desc_req, Active_EP_req, Simple_Desc_req | `ZdpCodec_NodeDescReq`, `ZdpCodec_ActiveEpReq`, `ZdpCodec_SimpleDescReq` | the interview, `device_interview.c` | `DeviceInterview_OnZdpRsp` with `ZdpCodec_ParseNodeDescRsp` and its kin |
| Bind_req, Unbind_req, Mgmt_Bind_req | `ZdpCodec_BindReq`, `ZdpCodec_UnbindReq`, `ZdpCodec_MgmtBindReq` | the binding round, `device_bind.c` | `DeviceBind_OnIndication` with `ZdpCodec_ParseBindRsp`, `ZdpCodec_ParseMgmtBindRsp` |
| Mgmt_Lqi_req | `ZdpCodec_MgmtLqiReq` | the neighbour tables' round, `zdp_mgmt_lqi.c` | `ZdpMgmtLqi_OnIndication` with `ZdpCodec_ParseMgmtLqiRsp` |
| Mgmt_Leave_req | `ZdpCodec_MgmtLeaveReq` | `Device_Delete` | no one waits for it |
| Mgmt_Permit_Joining_req | `ZdpCodec_MgmtPermitJoiningReq` | zigbee itself, `zigbee.c` | zigbee |
| Read Attributes | `ZclCodec_ReadAttributes`, `ZclCodec_ReadAttributesMfr` | the item reads, `device_read.c`; the interview; a change's read back | `DeviceRead_OnIndication`; the values set by `DeviceParse_Indication` |
| Configure Reporting, Read Reporting Configuration | `ZclCodec_ConfigureReporting`, `ZclCodec_ReadReportingConfig` | the binding round, `device_bind.c` | `DeviceBind_OnIndication` |
| Report Attributes | the device | `Device_OnIndication` | `DeviceParse_Indication` |
| Write Attributes | `ZclCodec_WriteAttribute` | a change, `device_change.c` | `DeviceChange_OnIndication` with `ZclCodec_ParseWriteAttributesRsp` |
| A cluster's command | `ZclCodec_Command` | a change, `Device_ChangeByCommands`; to a group, `Device_GroupCommands` | `DeviceChange_OnIndication`; a groupcast, no one |
| Groups and Scenes commands | `ZclCodec_AddGroup`, `ZclCodec_SceneOfGroup` and their kin | group, `group.c` | `Group_OnIndication` |
| Default Response | `ZclCodec_DefaultResponse` | zcl_server, `ZclServer_OnIndication` | — |

## Receiving

A frame comes in on the network thread and is sorted twice: first by the stack, then by the device layer.

![A column read top to bottom, from the RCP to the model, with exits to the right. On the network thread, phoscon_zbstack sorts first: a device announcement leaves as a join, which adds and interviews a new device, and a ZDP request to the coordinator is answered by the stack and goes no further. Everything else goes up through zigbee as an indication and crosses to the core thread. There the device layer finds the sender: one it does not know is added and interviewed when the frame carries its IEEE address, and dropped when not. The highlighted step offers the frame to everything waiting on that device: the interview, the binding round, the item read, the request and the OTA answer, each taking only its own answer. For a device with resources, the frame then goes through the DDF parse, which sets the device's items in the model.](../images/zigbee-receiving.png)

Once the device layer has found the sender, no single sender owns the frame. Everything waiting on that device sees it.

Joins, leaves, address changes and polls from sleeping devices come up as zigbee messages of their own, not as frames.

A join sets a chain going. The new device is interviewed, matched to its DDF and bound, and from then on it reports by itself.

![A sequence across the device layer, zigbee, phoscon_zbstack with the RCP, and a new device. The device joins and announces itself to the stack, which passes the join up through zigbee as ZIGBEE_M_DEVICE_ANNCE; the device layer adds the device and starts the interview. Then four questions and their answers cross zigbee and the stack: the node descriptor, the active endpoints, each endpoint's simple descriptor, and Basic's manufacturer and model. A DDF matches. The binding round then reads the device's binding table and makes each binding the table lacks. It reads the device's reports back and configures any that differ from the DDF. Last, highlighted, the device reports its attributes by itself.](../images/zigbee-join.png)

A poll means the device is listening right now, so whatever waits to be sent to it goes out.

![A sequence across the device layer, zigbee, phoscon_zbstack as the parent, and a sleeping device. An item read for the sleeper is due but waits. The sleeper wakes and polls. The stack passes the poll up through zigbee, and ZIGBEE_M_POLLED, highlighted, tells the device layer the device listens now. What waits for it is sent. The request goes through zigbee to the stack, which holds it for the child. When the sleeper polls again soon after, the frame goes out as the poll's answer, and the device's answer comes up like any frame.](../images/zigbee-poll.png)

A sleeper whose parent is a router polls the router, which holds its frames instead.

## Sending

Every sender hands its request to apsde's one send, `Apsde_DataRequest`. From there, the way to the radio is the same for all.

![One row from left to right, from apsde on the core thread to the RCP. Its one send, Apsde_DataRequest, hands the request to the core actor, which crosses it to the network thread as a zigbee message. There the zigbee actor takes it into the request table, highlighted, where it waits twice: queued until the stack takes it, then sent until the stack reports its outcome. The stack sends it out through the RCP. Dashed lines drop from the zigbee actor and from both table states into one confirm line, which runs back to apsde: a request not taken, a request refused or flushed, and a request's outcome or deadline all end the same way, as its one confirm.](../images/zigbee-sending.png)

Every request gets exactly one confirm, whether the frame went out, failed, or never got that far.

Each sender decides for itself whether a device can be sent to right now. A sleeping device is sent to only just after it was heard.

## Layers

The device layer builds the frame, and zigbee carries it without reading it. Below zigbee, each layer of the stack adds its header on the way out and takes it off on the way in.

![Rows of modules from top to bottom, in the order a frame goes out, with an arrow down for the way out and one up for the way in. Beside each row is the frame as that module sees it. On the core thread, the DDF gives a ZCL command's payload, and device builds the ZCL or ZDP frame and adds the APS fields; the ZCL or ZDP frame is highlighted, and only these two rows show it. On the network thread, zigbee carries the fields and the frame as a payload it does not read. The stack's aps adds the APS header around that payload, and nwk, mac and rcp add the NWK and MAC headers and the Spinel link's framing around a payload that now holds APS too. The one exception branches off aps: ZDP for the coordinator goes to the stack's zdo, which answers requests and reads announcements.](../images/zigbee-layers.png)

Apart from ZDP for the coordinator, which the stack answers itself, only the core thread opens a frame. ZDP responses from devices go up to device like any other frame. Along with the frame, device picks the APS fields: destination, endpoints, profile and cluster.

A ZCL payload has three sources. A REST command's comes from its DDF command, and an attribute write's value from the item's DDF write function. The interview, the binding round and item reads build their own requests with the zcl and zdp codecs. On the way in, device sorts frames into ZDP and ZCL by profile, and each waiting sender reads its answer with the matching codec. Then the DDF's parse functions take the item values out of the frame.

## Senders

Eight senders on the core thread start requests to devices, and each sends through apsde's one send, `Apsde_DataRequest`.

![A column of eight senders inside the core thread, all with arrows into one highlighted box, apsde, its Apsde_DataRequest, which leads on to zigbee on the network thread. The first sender, the request, is started by a REST client through rest. The other seven start on their own, each with its cause written beside it: the interview on a join or on a frame from a device not interviewed yet; the binding round when its interview is done, on an announcement, or when it is due again; the item reads on the read tick, one device at a time while the network is up; the OTA answer when a device asks for a new image; group when a group or a scene changed or a light was heard; zcl_server on a device's frame or a zone to enrol; the Mgmt_Lqi round a minute after its last table while the network is up. A note under them says the core actor's one timer wakes each sender at its next deadline.](../images/zigbee-senders.png)

Only the request comes from a user. The others start on what the network reports, or on the core actor's timer.

**Request.** A REST client posts commands for a sub-device. Once the device can be sent to, the request sends its frames one at a time, each after the confirm of the one before. Then it waits for the device to show its items at their targets.

**Interview.** Starts when a device joins, or when a frame comes from a device that hasn't been interviewed yet. Each step sends one ZDP or ZCL request and waits for its confirm and the device's reply.

**Binding round.** Starts when the interview is done, again when the device announces itself, and then on its own schedule. It sets up bindings and reporting as the DDF says. Each request waits for its confirm and the reply.

**Item reads.** While the network is up, a tick visits one device at a time and reads the items that are due. Each read waits for its confirm and the reply.

**OTA answer.** A device that asks for a new firmware image is told at once that none is available. Nothing waits for this answer.

**group.** Adds lights to groups and removes them with the Groups cluster, reads their membership, and stores and recalls scenes with the Scenes cluster. A scene's store and recall go to the group as a groupcast.

**zcl_server.** Answers a device's frames as the coordinator's endpoint, and enrols IAS zones.

**Mgmt_Lqi round.** Reads the coordinator's neighbour table and each reachable router's in turn, one a minute, page by page with Mgmt_Lqi_req.

The stack also sends on its own, outside apsde. It answers ZDP requests to the coordinator.

## Answers

An answer comes back at three levels, and each finds what was sent in its own way.

![A sequence with four lifelines: a REST client, the core thread, the network thread and the device. In the first part, a REST client posts commands and gets the request's id back at once. The core thread sends a data request with a tag, the network sends the ZCL command, and the network's confirm comes back with the same tag. Later the device reports its attributes, and the indication through the DDF sets the item at its target; that answer is highlighted, and the core thread sends the handled event with the request id to the REST client. In the second part, a sender waiting for a reply sends a read; the device's response comes up as an indication found by its device, cluster and sequence number, highlighted, and the confirm with the same tag can arrive after it.](../images/zigbee-answers.png)

- **The network's confirm** carries the tag apsde gave the request. Its top four bits name the owner: a machine of the device layer, a device no machine waits on, the Mgmt_Lqi round, or no one. A machine's tag also names the device, the machine and its step. So the confirm goes straight to its sender, and a late confirm from an earlier step isn't taken for the current one.
- **A device's reply** comes up as an indication like any other frame. Only the device layer decides whether a frame is a reply. Each sender waiting on that device looks for its own by cluster and sequence number, and takes it even if it comes before the confirm.
- **The REST client** gets the request's id at once. Later it learns on the WebSocket, under the same id, how the request ended.

Two senders can wait on the same device at once, and the cluster doesn't always tell their answers apart. The ZCL sequence number does.

![A sequence between a counter, an item read, a request and one light. The item read takes number 41 from the counter and sends Read Attributes with it. The request takes 42 and sends Move to Level. The light answers the command first, with a Default Response numbered 42, which reaches the request. Then it answers the read with its response numbered 41, which reaches the item read. Both answers are highlighted as matched.](../images/zigbee-seq.png)

Every ZCL frame takes its number from apsde's ZCL counter, and every ZDP request from its ZDP counter, so their answers never mix. Each sender keeps the number it sent and takes only the answer that carries it.

A request ends when its items are at their targets. It usually sees that in the device's own frames, once the DDF has set the items. A Default Response that refuses one of its commands ends it early, as refused.

## Rules

- Zigbee messages carry only p4's own types, never the stack's.

## Related docs

- [zigbee](../modules/zigbee.md): the network, its request table and its messages.
- [device](../modules/device.md): the senders, the interview among them, and how a frame is taken apart.
- [ddf](../modules/ddf.md): the device descriptions and their functions.
- [rest](../modules/rest.md): the REST API.
- [zcl](../modules/zcl.md): the Cluster Library codec.
- [zdp](../modules/zdp.md): the device profile codec.
- phoscon_zbstack: the Zigbee stack.
