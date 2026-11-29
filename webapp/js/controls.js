/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* Pure: what a device's sub-devices can be told from the page, from the REST API's own
   answers: a sub-device's commands as GET …/commands lists them (ddf-commands.md §7), so
   a control is there only where p4 offers its command, its range the command's.
   And how a sub-device's values in the snapshot read for a control. */

/* The range of a command's parameter, as the listing gives it, else the fallback. */
function rangeOf(listing, command, param, fallback) {
    const range = listing && listing[command] && listing[command].params && listing[command].params[param] &&
                  listing[command].params[param].range;

    return Array.isArray(range) && range.length === 2 ? {min: range[0], max: range[1]} : fallback;
}

/* A sub-device's controls: on and off when it is offered both, brightness when it is
   offered bri/on, which switches it on as the slider moves, or else bri, and colour
   temperature when it is offered ct; the brightness's command named. None: null. */
export function subControls(uniqueid, type, listing) {
    if (!listing || typeof listing !== 'object')
        return null;

    const briCommand = ['bri/on', 'bri'].find((name) => listing[name]) || null;
    const control = {
        uniqueid,
        type: type || '',
        onoff: Boolean(listing.on && listing.off),
        bri: briCommand ? {...rangeOf(listing, briCommand, 'bri', {min: 1, max: 254}), command: briCommand} : null,
        ct: listing.ct ? rangeOf(listing, 'ct', 'ct', {min: 153, max: 500}) : null,
    };

    return control.onoff || control.bri || control.ct ? control : null;
}

/* A device's sub-devices as GET /devices/<uniqueid> lists them, with each one's listing,
   in the same order: those with a control, each at its index among the sub-devices. */
export function deviceControls(device, listings) {
    const subs = (device && Array.isArray(device.subdevices)) ? device.subdevices : [];
    const controls = [];

    subs.forEach((sub, index) => {
        const control = subControls(sub && sub.uniqueid, sub && sub.type, listings ? listings[index] : null);

        if (control)
            controls.push({...control, index});
    });

    return controls;
}

/* The value of name among a sub-device's in the snapshot, [[name, value], …]; undefined
   when it gave none in this run. */
export function valueOf(values, index, name) {
    const sub = Array.isArray(values) ? values[index] : null;
    const pair = Array.isArray(sub) ? sub.find((entry) => entry[0] === name) : null;
    return pair ? pair[1] : undefined;
}

/* How long a control holds what was asked for, waiting for the device to report it. */
export const HOLD_MS = 10000;

/* What a control shows: the value asked for while the device has not reported it yet,
   HOLD_MS at most, so a light moving to a brightness in steps, or a report that comes late,
   does not move the control back; else what the device reported. hold is {target, at}, or
   null; near how far a reported number may be from the target and count as it. The hold
   that stands, or null once it is let go. */
export function settle(hold, reported, now, near = 0) {
    if (!hold)
        return {value: reported, hold: null};

    const reached = reported !== undefined &&
                    (typeof hold.target === 'boolean' ? reported === hold.target : Math.abs(reported - hold.target) <= near);

    if (reached || now - hold.at > HOLD_MS)
        return {value: reported, hold: null};

    return {value: hold.target, hold};
}

/* a brightness of 0 to 254 as a share, 1 % at least while it is on, as the State column shows it */
export function percentOf(bri) {
    return bri > 0 ? Math.max(Math.round((bri / 254) * 100), 1) : 0;
}

/* mired as kelvin, rounded to 50, as the slider's figure */
export function kelvinOf(mired) {
    return mired > 0 ? Math.round(1000000 / mired / 50) * 50 : null;
}

/* joining's seconds left as m:ss */
export function clockOf(seconds) {
    const s = Math.max(Math.floor(seconds || 0), 0);
    return Math.floor(s / 60) + ':' + String(s % 60).padStart(2, '0');
}
