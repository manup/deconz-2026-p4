/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The Plan page's devices and their pins, without a browser: the pin of each device the
   plan places, and, of each device of the snapshot the plan's file has no mark for, what
   GET /devices/<uniqueid> answered, so it is drawn with a mark of its own at its pin or
   listed as not on the plan. The REST API is passed in, so the suite runs it on a fake.

   A pin is read with GET …/position and put with PUT …/position, shown at once and put back
   as it was when the PUT is refused, onRefused told why. A read answered while a device's
   PUT is not, or begun before the PUT was answered, is let go, so a GET sent before a pin,
   or before the pin's answer, never takes it away. Reads go POOL at a
   time.

   A device without a mark is asked its name and sub-devices once its snapshot counts
   sub-devices for it, again when it counts others, when the stream adds a light or a
   sensor of it, and, each time the page reads again, while it was never answered with
   any. One round of asking runs at a time, one asked for meanwhile after it; a round that
   sees the key change starts again, all read with the old key forgotten. onChange is told
   whenever what the plan shows of them may have changed, with whether a device was newly
   answered. */

import {keyOf} from './network.js';
import {PINNED_ID, deviceKeyOf, toMap, toPlan, unmarkedOf, unmarkedPlaces} from './places.js';

export const POOL = 4;

/* run(item) for each of items, at most limit at once. */
export async function eachPooled(items, limit, run) {
    let next = 0;
    const worker = async () => {
        while (next < items.length)
            await run(items[next++]);
    };
    await Promise.all(Array.from({length: Math.min(limit, items.length)}, worker));
}

export function createPlanPlaces({api, onChange = () => {}, onRefused = () => {}}) {
    let version = api.version();
    let devices = null;                 /* the snapshot's devices */
    let coordinator = null;             /* the coordinator's key */
    let marked = new Set();             /* the devices a mark of the plan's file is bound to */
    let pins = new Map();               /* a device → its pin, a point of the plan */
    let stamps = new Map();             /* a device → when its last PUT was answered, as reads are counted */
    let stamp = 0;
    const putting = new Map();          /* a device → its PUTs not answered yet, counted */
    let pinsRead = new Set();           /* the devices without a mark whose pin was read */
    let answers = new Map();            /* a device without a mark → {count, name, subdevices, isStale} */
    const addedMarkIds = new Map();     /* a device → the id of its mark added to the plan, the same for the page's life */
    let isAsking = false;
    let isAskedAgain = false;
    let unmarkedSignature = '';

    function forgetOldKey() {
        if (api.version() === version)
            return;
        version = api.version();
        pins = new Map();
        stamps = new Map();
        pinsRead = new Set();
        answers = new Map();
        unmarkedSignature = '';
    }

    const unmarked = () => unmarkedOf(devices, coordinator, marked);

    function subdeviceCounts() {
        return new Map((devices || []).map((device) => [keyOf(device.ieee), (device.values || []).length]));
    }

    /* A device's pin read; false when it could not be, a device p4 does not know read as not
       pinned. */
    async function readPin(key) {
        const begun = ++stamp;
        const asked = api.version();
        let position;

        try {
            position = await api.position(key);
        } catch (error) {
            if (error.status !== 404)
                return false;
            position = null;
        }

        if (asked !== api.version() || putting.has(key) || (stamps.get(key) || 0) > begun)
            return true;

        if (position && position.pinned && Number.isFinite(position.x) && Number.isFinite(position.y))
            pins.set(key, toPlan(position));
        else
            pins.delete(key);
        return true;
    }

    /* A device's name and sub-devices, count the snapshot's now; one that cannot be read keeps
       what was answered before, one p4 does not know has none. Whether it has any now. */
    async function readAnswer(key, count) {
        const asked = api.version();
        let answer;

        try {
            const device = await api.device(key);
            answer = {count, name: typeof device.name === 'string' ? device.name : '', isStale: false,
                      subdevices: Array.isArray(device.subdevices) ? device.subdevices.filter(Boolean) : []};
        } catch (error) {
            const before = answers.get(key);
            answer = before && error.status !== 404 ? {...before, count, isStale: false} :
                {count, name: '', subdevices: [], isStale: false};
        }

        if (asked !== api.version())
            return false;
        answers.set(key, answer);
        return answer.subdevices.length > 0;
    }

    /* The devices without a mark read as they are not yet: a pin not read, an answer not
       had, stale, or of another count. */
    async function ask() {
        if (isAsking) {
            isAskedAgain = true;
            return;
        }

        isAsking = true;

        try {
            do {
                isAskedAgain = false;
                forgetOldKey();
                const asked = api.version();
                const counts = subdeviceCounts();
                const keys = unmarked();
                let isAnswered = false;

                await eachPooled(keys.filter((key) => !pinsRead.has(key)), POOL, async (key) => {
                    if (await readPin(key) && asked === api.version())
                        pinsRead.add(key);
                });
                await eachPooled(keys.filter((key) => {
                    const answer = answers.get(key);
                    return !answer || answer.isStale || answer.count !== counts.get(key);
                }), POOL, async (key) => {
                    isAnswered = (await readAnswer(key, counts.get(key))) || isAnswered;
                });

                /* the key changed meanwhile: what was read is let go, and all asked again */
                if (asked !== api.version()) {
                    isAskedAgain = true;
                    continue;
                }

                onChange({isAnswered});
            } while (isAskedAgain);
        } finally {
            isAsking = false;
        }
    }

    /* Each pin of keys read again. */
    async function readPins(keys) {
        forgetOldKey();
        await eachPooled([...keys], POOL, readPin);
        onChange({isAnswered: false});
    }

    function idOf(key) {
        if (!addedMarkIds.has(key))
            addedMarkIds.set(key, PINNED_ID + addedMarkIds.size);
        return addedMarkIds.get(key);
    }

    return {
        ask,

        /* The snapshot's devices, the coordinator's key and the devices the plan's file has a
           mark for; asked as needed when those without a mark, or their sub-devices' counts,
           changed. */
        setNetwork(next) {
            devices = next.devices;
            coordinator = next.coordinator;
            marked = next.marked;
            const counts = subdeviceCounts();
            const signature = unmarked().map((key) => key + ':' + counts.get(key)).join(',');
            if (signature !== unmarkedSignature) {
                unmarkedSignature = signature;
                ask();
            }
        },

        readPins,

        /* Everything read again as the page is shown: every pin it places, and the answer of a
           device never answered with sub-devices; the rest kept. */
        async readAgain(placed) {
            forgetOldKey();
            for (const answer of answers.values()) {
                if (answer.subdevices.length === 0)
                    answer.isStale = true;
            }
            await readPins(new Set([...placed, ...unmarked()]));
            await ask();
        },

        /* A light or a sensor added by the stream: its device asked again. */
        heardAdded(resource) {
            const key = deviceKeyOf(resource);
            if (key && answers.has(key))
                answers.get(key).isStale = true;
            ask();
        },

        /* The device's pin, a point of the plan; undefined when it is not pinned. */
        pinOf: (key) => pins.get(key),

        /* A device pinned at point: shown at once, then put; put back as it was when refused.
           Whether it was kept. */
        async pin(key, point) {
            const before = pins.get(key);
            const p = toMap(point);
            pins.set(key, point);
            putting.set(key, (putting.get(key) || 0) + 1);
            onChange({isAnswered: false});

            try {
                await api.pin(key, Math.round(p.x), Math.round(p.y));
                return true;
            } catch (error) {
                if (pins.get(key) === point) {
                    if (before)
                        pins.set(key, before);
                    else
                        pins.delete(key);
                }
                onRefused(error);
                return false;
            } finally {
                const left = putting.get(key) - 1;
                if (left > 0)
                    putting.set(key, left);
                else
                    putting.delete(key);
                stamps.set(key, ++stamp);
                onChange({isAnswered: false});
            }
        },

        /* What the plan shows of the devices without a mark: `marks`, each pinned one's at its
           pin, [{key, id, file, at, subdevices}]; `rows`, the others answered with sub-devices,
           [{key, name}] by name, nameless(key) naming one of no name. */
        arranged(nameless) {
            const {marks, rows} = unmarkedPlaces(unmarked(), pins, answers, nameless);
            return {marks: marks.map((m) => ({...m, id: idOf(m.key), subdevices: answers.get(m.key).subdevices})), rows};
        },
    };
}
