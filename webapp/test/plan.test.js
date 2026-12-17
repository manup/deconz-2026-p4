/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

import {test} from 'node:test';
import assert from 'node:assert/strict';
import {BACKOFF_MS, ChangeStream, DEFAULT_PLAN, LINK_CLASSID, inputsOf as inputsOfResource, bindingsOf, devicesBound, pictureDevices, devicesBoundElsewhere, planShown, plansOf, withDevices, callsOf, changeOf, changesOfAnswer, createMissed, graphicOf, heardOf, inputsFor,
        inputsOf, isDrawnOn, isGraphicName, createGraphicFiles, isLit, isReachChange, isUnreachable, listingOf, planFiles, reachableOf, summaryOf,
        isSwitchable, unreachableDevices, withChange} from '../js/plan.js';

test('an instance\'s resources by its chain, of the plan named and the links of its class alone', () => {
    const links = {
        1: {classid: LINK_CLASSID, links: ['/graphics/plan/ground/208', '/lights/8']},
        2: {classid: LINK_CLASSID, links: ['/graphics/plan/ground/17/4', '/sensors/6', '/sensors/7', '/groups/1']},
        3: {classid: 3001, links: ['/graphics/plan/ground/9', '/lights/1']},
        4: {classid: LINK_CLASSID, links: ['/graphics/plan/upstairs/5', '/lights/2']},
        5: {classid: LINK_CLASSID, links: ['/graphics/plan/ground/x', '/lights/3']},
        6: {classid: LINK_CLASSID, links: []},
        7: null,
    };
    const bound = bindingsOf(links, 'plan/ground');
    assert.deepEqual([...bound], [['208', ['/lights/8']], ['17/4', ['/sensors/6', '/sensors/7']]],
                     'a group is no resource an instance follows');
});

test('a resource\'s inputs: its state\'s and config\'s numbers and yes or no, its colour by its mode', () => {
    assert.deepEqual(inputsOf({state: {on: true, bri: 180, ct: 370, colormode: 'ct', alert: 'none'},
                               config: {battery: 87, reachable: true}}),
                     {'state/on': true, 'state/bri': 180, 'state/ct': 370, 'config/battery': 87,
                      'config/reachable': true, 'state/colormode': {ct: 370}});
    assert.deepEqual(inputsOf({state: {xy: [0.4, 0.4], colormode: 'xy'}})['state/colormode'], {xy: [0.4, 0.4]});
    assert.deepEqual(inputsOf({state: {hue: 1000, sat: 200, colormode: 'hs'}})['state/colormode'], {hs: [1000, 200]});
    assert.equal(inputsOf({state: {colormode: 'xy'}})['state/colormode'], undefined);
    assert.deepEqual(inputsOf(undefined), {});
});

test('toggle switches a light the instance follows; a sensor and other events ask nothing', () => {
    const known = new Map([['/lights/8', {state: {on: true}}], ['/lights/4', {state: {on: false}}],
                           ['/sensors/3', {state: {power: 4}}]]);
    assert.deepEqual(callsOf({name: 'toggle'}, ['/lights/8', '/sensors/3'], known),
                     [{path: '/lights/8/state', body: {on: false}}]);
    assert.deepEqual(callsOf({name: 'toggle'}, ['/lights/4'], known), [{path: '/lights/4/state', body: {on: true}}]);
    assert.deepEqual(callsOf({name: 'on'}, ['/lights/8'], known), [{path: '/lights/8/state', body: {on: true}}]);
    assert.deepEqual(callsOf({name: 'button', value: 1002}, ['/lights/8'], known), []);
    assert.deepEqual(callsOf({name: 'toggle'}, ['/lights/99'], known), []);

    known.set('/lights/1', {state: {reachable: true}});
    assert.ok(!isSwitchable(known.get('/lights/1')), 'a range extender has no on');
    assert.deepEqual(callsOf({name: 'toggle'}, ['/lights/1'], known), []);
});

test('a file an instance names is asked for only by a name of the library\'s form', () => {
    assert.ok(isGraphicName('light/glow'));
    assert.ok(!isGraphicName('../..'));
    assert.ok(!isGraphicName('light/glow?x=1'));
    assert.ok(!isGraphicName(''));
});

test('a change of deCONZ v2\'s stream, laid over what was heard', () => {
    assert.deepEqual(changeOf({t: 'event', e: 'changed', r: 'sensors', id: '6', state: {presence: true}}),
                     {address: '/sensors/6', state: {presence: true}, config: null});
    assert.equal(changeOf({t: 'event', e: 'changed', r: 'groups', id: '1', state: {}}), null);
    assert.equal(changeOf({t: 'event', e: 'added', r: 'lights', id: '1'}), null);
    assert.equal(changeOf({t: 'event', e: 'changed', r: 'lights', id: '../1'}), null);
    assert.deepEqual(withChange({name: 'A', state: {on: true, bri: 3}}, {state: {bri: 9}, config: null}),
                     {name: 'A', state: {on: true, bri: 9}, config: undefined});
});

test('a PUT\'s answer, each success a change of what was heard, so a page that missed the light\'s last change is put right', () => {
    assert.deepEqual(changesOfAnswer([{success: {'/lights/5/state/on': false}}, {success: {'/sensors/3/config/on': true}}]),
                     [{address: '/lights/5', state: {on: false}, config: null},
                      {address: '/sensors/3', state: null, config: {on: true}}]);
    assert.deepEqual(changesOfAnswer([{error: {type: 7, address: '/lights/5/state/bri'}}]), []);
    assert.deepEqual(changesOfAnswer([{success: {'/groups/1/action/on': true}}, {success: {'/lights/5/name': 'A'}}]), []);
    assert.deepEqual(changesOfAnswer(null), []);

    /* the page missed the light going off: its toggle asks for off, which the light has */
    const known = new Map([['/lights/5', {state: {on: true, reachable: true}}]]);
    assert.deepEqual(callsOf({name: 'toggle'}, ['/lights/5'], known), [{path: '/lights/5/state', body: {on: false}}]);
    const [change] = changesOfAnswer([{success: {'/lights/5/state/on': false}}]);
    known.set(change.address, withChange(known.get(change.address), change));
    assert.deepEqual(callsOf({name: 'toggle'}, ['/lights/5'], known), [{path: '/lights/5/state', body: {on: true}}],
                     'the answer heard, the next toggle switches it on');
});

test('a light or a sensor added or deleted, as deCONZ v2\'s stream tells it', () => {
    const plug = {name: 'Plug 9', type: 'Smart plug', uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01', state: {on: false}};
    assert.deepEqual(listingOf({t: 'event', e: 'added', r: 'lights', id: '9', light: plug, uniqueid: plug.uniqueid}),
                     {address: '/lights/9', resource: plug});
    assert.deepEqual(listingOf({t: 'event', e: 'deleted', r: 'sensors', id: '4', uniqueid: 'x'}),
                     {address: '/sensors/4', resource: null});
    assert.equal(listingOf({t: 'event', e: 'added', r: 'lights', id: '9'}), null, 'added with nothing of it');
    assert.equal(listingOf({t: 'event', e: 'added', r: 'groups', id: '1', group: {}}), null);
    assert.equal(listingOf({t: 'event', e: 'changed', r: 'lights', id: '9', state: {}}), null);
    assert.equal(listingOf({t: 'event', e: 'deleted', r: 'lights', id: '../9'}), null);
});

test('a graphic file put or removed, as p4 tells the sockets that asked', () => {
    assert.equal(graphicOf({t: 'event', e: 'added', r: 'graphics', id: 'plan/ground', hash: 'ab'}), 'plan/ground');
    assert.equal(graphicOf({t: 'event', e: 'deleted', r: 'graphics', id: 'light/glow'}), 'light/glow');
    assert.equal(graphicOf({t: 'event', e: 'changed', r: 'graphics', id: '../x'}), null);
    assert.equal(graphicOf({t: 'event', e: 'changed', r: 'lights', id: '1'}), null);
});

test('the stream hands on changes and opens again after its backoff', () => {
    const sockets = [];
    const timers = [];
    const changes = [];
    const listings = [];
    const sentTexts = [];
    const graphics = [];
    class FakeSocket {
        constructor(url) {
            this.url = url;
            sockets.push(this);
        }
        send(text) {
            sentTexts.push(text);
        }
        close() {
            this.closed = true;
        }
    }
    let reopened = 0;
    const stream = new ChangeStream({url: 'ws://h/', WebSocket: FakeSocket, setTimeout: (run, ms) => timers.push([run, ms]),
                                     clearTimeout() {}, onChange: (c) => changes.push(c), onReopen: () => reopened++,
                                     onListing: (l) => listings.push(l), onGraphic: (name) => graphics.push(name)});
    stream.start();
    sockets[0].onopen();
    assert.deepEqual(sentTexts, ['{"graphics": true}'], 'the socket asks for the graphic files\' changes');
    sockets[0].onmessage({data: '{"t":"event","e":"changed","r":"graphics","id":"plan/ground","hash":"ab"}'});
    assert.deepEqual(graphics, ['plan/ground']);
    sockets[0].onmessage({data: '{"t":"event","e":"changed","r":"lights","id":"8","state":{"on":false}}'});
    sockets[0].onmessage({data: 'not json'});
    assert.deepEqual(changes, [{address: '/lights/8', state: {on: false}, config: null}]);
    sockets[0].onmessage({data: '{"t":"event","e":"deleted","r":"lights","id":"8"}'});
    assert.deepEqual(listings, [{address: '/lights/8', resource: null}]);

    sockets[0].onclose();
    assert.equal(timers[0][1], BACKOFF_MS[0]);
    timers[0][0]();
    assert.equal(sockets.length, 2);
    assert.equal(reopened, 0);
    sockets[1].onopen();
    assert.equal(reopened, 1, 'opened again after one closed: changes went by unheard');
    sockets[1].onclose();
    assert.equal(timers[1][1], BACKOFF_MS[0], 'one that opened starts the backoff again');
    timers[1][0]();
    sockets[2].onclose();
    assert.equal(timers[2][1], BACKOFF_MS[1], 'one that never opened waits longer');

    timers[2][0]();
    stream.stop();
    assert.ok(sockets[3].closed, 'stopped, its socket is closed');

    stream.start();
    sockets[4].onopen();
    assert.equal(reopened, 1, 'started again, as the page is shown: its first socket is no reopening');
});

test('a mark says its device\'s name and state in the map\'s words, the values it reads alone', () => {
    const known = new Map([
        ['/sensors/12', {name: 'LightLevel 12', state: {lux: 191, dark: false, lightlevel: 22000}}],
        ['/sensors/6', {name: 'Presence 6', state: {presence: false}, config: {battery: 9, on: true, reachable: true}}],
        ['/sensors/30', {name: 'Leak 30', state: {water: true}}],
        ['/lights/5', {name: 'Light 5', state: {on: true, bri: 122, ct: 370, colormode: 'ct', reachable: true}}],
    ]);
    assert.deepEqual(summaryOf(['/sensors/12'], known), {name: 'LightLevel 12', state: '191 lx', attention: false,
                                                         isUnreachable: false}, 'its dark flag and raw level left out');
    assert.deepEqual(summaryOf(['/lights/5'], known), {name: 'Light 5', state: 'on · 48 %', attention: false,
                                                       isUnreachable: false});
    assert.deepEqual(summaryOf(['/sensors/30'], known), {name: 'Leak 30', state: 'water', attention: true, isUnreachable: false},
                     'an alarm gone off asks to be looked at');
    assert.equal(summaryOf(['/lights/99'], known), null, 'none heard: nothing said');
});

test('under a mark, whose picture shows on and off, "on" is said only when nothing else is', () => {
    const known = new Map([
        ['/lights/5', {name: 'Light 5', state: {on: true, bri: 160, reachable: true}}],
        ['/lights/6', {name: 'Light 6', state: {on: false, bri: 160, reachable: true}}],
        ['/lights/7', {name: 'Plug 7', state: {on: true, reachable: true}}],
        ['/sensors/20', {name: 'Power 20', state: {power: 64, voltage: 231, current: 290}, config: {reachable: true}}],
        ['/lights/8', {name: 'Lamp 8', state: {on: true, reachable: true}}],
        ['/lights/9', {name: 'Lamp 9', state: {on: true, bri: 160, reachable: false}}],
    ]);
    const under = (resources) => summaryOf(resources, known, true).state;

    assert.equal(under(['/lights/5']), '63 %', 'a dimmable light on: its brightness');
    assert.equal(under(['/lights/7', '/sensors/20']), '64 W', 'a plug on: its power, the two words of the map less "on"');
    assert.equal(under(['/lights/8']), 'on', 'on and off alone: "on"');
    assert.equal(under(['/lights/6']), 'off', '"off" always');
    assert.equal(under(['/lights/9']), 'unreachable');
    assert.equal(summaryOf(['/lights/5'], known).state, 'on · 63 %', 'a row beside the plan says "on" as the map does');
    assert.equal(summaryOf(['/lights/7', '/sensors/20'], known).state, 'on · 64 W');
});

test('a plan and every file it names, to any depth; one that cannot be read is none, a name not of the form never asked', async () => {
    const file = (...names) => ({instances: names.map((n) => ({file: n}))});
    const docs = {'plan/ground': file('mark/light', 'opening/door', '../etc', ''), 'opening/door': file('mark/light'),
                  'mark/light': file()};
    const asked = [];
    const docOf = (name) => {
        asked.push(name);
        return name in docs ? Promise.resolve(docs[name]) : Promise.reject(new Error('404'));
    };
    const found = await planFiles(docOf, 'plan/ground');
    assert.equal(found.plan, docs['plan/ground']);
    assert.equal(found.resolve('opening/door'), docs['opening/door']);
    assert.equal(found.resolve('mark/none'), null);
    assert.deepEqual([...found.names], ['plan/ground', 'mark/light', 'opening/door']);
    assert.deepEqual(asked, ['plan/ground', 'mark/light', 'opening/door'], 'each once, nothing else');
    await assert.rejects(planFiles(docOf, 'plan/none'), 'the plan\'s own failure is the promise\'s');

    asked.length = 0;
    const more = await planFiles(docOf, 'plan/ground', ['mark/light', 'mark/device']);
    assert.deepEqual([...more.names], ['plan/ground', 'mark/light', 'mark/device', 'opening/door']);
    assert.deepEqual(asked, ['plan/ground', 'mark/light', 'mark/device', 'opening/door'], 'the files asked for besides, each once');
    assert.equal(more.resolve('mark/device'), null, 'one that cannot be read is none');
});

test('a plan\'s files asked at once: the files besides with the plan, each file\'s own as soon as it is read', async () => {
    const file = (...names) => ({instances: names.map((n) => ({file: n}))});
    const docs = {'plan/ground': file('opening/door', 'furniture/bed'), 'opening/door': file('mark/light'),
                  'furniture/bed': file(), 'mark/light': file(), 'mark/device': file()};
    const waiting = new Map();
    const asked = [];
    const docOf = (name) => {
        asked.push(name);
        return new Promise((done) => waiting.set(name, () => done(docs[name])));
    };
    const settle = () => new Promise((done) => setTimeout(done, 0));
    const found = planFiles(docOf, 'plan/ground', ['mark/device']);

    assert.deepEqual(asked, ['plan/ground', 'mark/device'], 'the files besides asked with the plan');
    waiting.get('plan/ground')();
    await settle();
    assert.deepEqual(asked, ['plan/ground', 'mark/device', 'opening/door', 'furniture/bed']);
    waiting.get('opening/door')();
    await settle();
    assert.deepEqual(asked.at(-1), 'mark/light', 'the door\'s own asked while the bed is still on its way');
    for (const name of ['furniture/bed', 'mark/light', 'mark/device'])
        waiting.get(name)();
    assert.equal((await found).resolve('mark/light'), docs['mark/light']);
});

test('a page\'s graphic files: each asked once by its name and style, kept, forgotten when put or removed', async () => {
    const asked = [];
    const docOf = (name, style) => {
        asked.push(style + ' ' + name);
        return name === 'plan/none' ? Promise.reject(new Error('404')) : Promise.resolve({name, style});
    };
    const files = createGraphicFiles(docOf);

    const [a, b] = [files.get('plan/ground', 'cute'), files.get('plan/ground', 'cute')];
    assert.equal(a, b, 'asked again while on its way: the same promise');
    assert.deepEqual(await a, {name: 'plan/ground', style: 'cute'});
    await files.get('plan/ground', '');
    await files.get('plan/ground', 'cute');
    assert.deepEqual(asked, ['cute plan/ground', ' plan/ground'], 'a style seen asks nothing');

    await assert.rejects(files.get('plan/none', ''));
    await assert.rejects(files.get('plan/none', ''));
    assert.equal(asked.filter((x) => x === ' plan/none').length, 2, 'one that could not be read is asked again');

    asked.length = 0;
    files.forget('plan/ground');
    await files.get('plan/ground', 'cute');
    await files.get('plan/ground', '');
    assert.deepEqual(asked, ['cute plan/ground', ' plan/ground'], 'put or removed: forgotten in every style');

    asked.length = 0;
    files.clear();
    await files.get('plan/ground', 'cute');
    assert.deepEqual(asked, ['cute plan/ground'], 'another key: all forgotten');
});

test('a mark is lit while its light or plug is on or someone is there', () => {
    const known = new Map([['/lights/1', {state: {on: false}}], ['/lights/3', {state: {on: true}}],
                           ['/sensors/6', {state: {presence: true}}], ['/sensors/5', {state: {temperature: 2000}}]]);
    assert.equal(isLit(['/lights/1'], known), false);
    assert.equal(isLit(['/lights/3'], known), true);
    assert.equal(isLit(['/sensors/6'], known), true);
    assert.equal(isLit(['/sensors/5', '/sensors/99'], known), false);
});

test('a resource says its device answers by a light\'s state.reachable or a sensor\'s config.reachable, or says nothing', () => {
    assert.equal(reachableOf({state: {on: true, reachable: false}}), false);
    assert.equal(reachableOf({state: {presence: true}, config: {reachable: true}}), true);
    assert.equal(reachableOf({state: {daylight: true}, config: {on: true}}), null, 'a daylight\'s says nothing');
    assert.equal(reachableOf({state: {reachable: 'no'}}), null, 'only a yes or a no');
    assert.equal(reachableOf(undefined), null);
});

test('a device does not answer when every resource of it that says so says it is not reachable', () => {
    const known = new Map([['/lights/8', {state: {on: true, reachable: false}}],
                           ['/sensors/3', {state: {power: 0}, config: {reachable: false}}],
                           ['/sensors/2', {state: {consumption: 12}, config: {reachable: true}}],
                           ['/sensors/1', {state: {daylight: true}, config: {on: true}}]]);

    assert.equal(isUnreachable(['/lights/8'], known), true);
    assert.equal(isUnreachable(['/lights/8', '/sensors/3'], known), true, 'all say so');
    assert.equal(isUnreachable(['/lights/8', '/sensors/3', '/sensors/2'], known), false, 'one says it answers: it does');
    assert.equal(isUnreachable(['/sensors/2', '/lights/8'], known), false, 'in whatever order');
    assert.equal(isUnreachable(['/lights/8', '/sensors/1'], known), true, 'one that says nothing left out');
    assert.equal(isUnreachable(['/sensors/1'], known), false, 'none says: taken to answer');
    assert.equal(isUnreachable(['/lights/99'], known), false, 'none heard: taken to answer');
});

test('a device that does not answer says so, is never lit and is given its inputs as if off and no one there', () => {
    const known = new Map([['/lights/8', {name: 'Stand Lamp', state: {on: true, bri: 199, xy: [0.458, 0.41], colormode: 'xy',
                                                                     reachable: false}}],
                           ['/sensors/6', {name: 'Motion', state: {presence: true}, config: {battery: 9, reachable: false}}],
                           ['/sensors/7', {name: 'Motion lux', state: {lux: 40}, config: {reachable: false}}]]);

    assert.deepEqual(summaryOf(['/lights/8'], known), {name: 'Stand Lamp', state: 'unreachable', attention: false,
                                                       isUnreachable: true});
    assert.equal(isLit(['/lights/8'], known), false, 'on as last heard, not lit');
    assert.equal(isLit(['/sensors/6', '/sensors/7'], known), false, 'someone there as last heard, not lit');
    assert.deepEqual(inputsFor(['/lights/8'], known),
                     {'state/on': false, 'state/bri': 199, 'state/reachable': false, 'state/colormode': {xy: [0.458, 0.41]}});
    assert.deepEqual(inputsFor(['/sensors/6', '/sensors/7'], known),
                     {'state/presence': false, 'state/lux': 40, 'config/battery': 9, 'config/reachable': false},
                     'no input made that its resources do not give');

    assert.deepEqual(callsOf({name: 'toggle'}, ['/lights/8'], known), [{path: '/lights/8/state', body: {on: true}}],
                     'a grey bulb last heard on is switched on, as it is drawn off');
    assert.equal(isDrawnOn('/lights/8', ['/lights/8'], known), false);

    /* reachable again: as before at once */
    known.set('/lights/8', withChange(known.get('/lights/8'), {state: {reachable: true}, config: null}));
    assert.equal(summaryOf(['/lights/8'], known).isUnreachable, false);
    assert.equal(isLit(['/lights/8'], known), true);
    assert.equal(inputsFor(['/lights/8'], known)['state/on'], true);
    assert.deepEqual(callsOf({name: 'toggle'}, ['/lights/8'], known), [{path: '/lights/8/state', body: {on: false}}]);
});

test('the devices that do not answer, by key, of every light and sensor heard', () => {
    const known = new Map([
        ['/lights/8', {uniqueid: '00:0b:57:ff:fe:00:00:08-01', state: {on: true, reachable: false}}],
        ['/lights/4', {uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01', state: {on: true, reachable: false}}],
        ['/sensors/3', {uniqueid: 'f0:d1:b8:be:24:0a:d5:6a-01-0b04', state: {power: 0}, config: {reachable: true}}],
        ['/sensors/6', {uniqueid: '00:17:88:01:02:00:21:f4-02-0406', state: {presence: true}, config: {reachable: false}}],
        ['/sensors/7', {uniqueid: '00:17:88:01:02:00:21:f4-02-0400', state: {lux: 9}, config: {reachable: false}}],
        ['/sensors/1', {uniqueid: '00:21:2e:ff:ff:0e:21:2e-01', state: {daylight: true}, config: {on: true}}],
        ['/sensors/40', {state: {flag: true}, config: {reachable: false}}],
    ]);

    assert.deepEqual([...unreachableDevices(known)].sort(), ['000b57fffe000008', '00178801020021f4'],
                     'the plug answers by its power sensor; the daylight says nothing; a CLIP sensor is of no device');
    assert.deepEqual([...unreachableDevices(new Map())], []);
});

test('what the stream says while the lights and sensors are read is laid over what the read answered', () => {
    const missed = createMissed();
    missed.heard({change: {address: '/lights/8', state: {reachable: false}, config: null}});
    const first = missed.begin();
    missed.heard({change: {address: '/lights/8', state: {on: false}, config: null}});
    const second = missed.begin();
    missed.heard({change: {address: '/sensors/6', state: null, config: {reachable: false}}});
    missed.heard({listing: {address: '/lights/9', resource: {name: 'New', state: {on: true}}}});
    missed.end(first);
    missed.heard({listing: {address: '/lights/4', resource: null}});

    assert.equal(first.length, 3, 'heard from its begin to its end, nothing before');
    assert.equal(second.length, 3, 'each read its own');

    const lights = {4: {state: {on: true}}, 8: {state: {on: true, reachable: true}}};
    const sensors = {6: {state: {presence: true}, config: {reachable: true}}};
    const known = heardOf(lights, sensors, first);
    assert.deepEqual([...known.keys()], ['/lights/4', '/lights/8', '/sensors/6', '/lights/9']);
    assert.deepEqual(known.get('/lights/8').state, {on: false, reachable: true}, 'the change over what the read answered');
    assert.equal(known.get('/sensors/6').config.reachable, false);
    assert.equal(lights[8].state.on, true, 'the answer itself left as it was');
    assert.equal(heardOf(lights, sensors, second).has('/lights/4'), false, 'one deleted meanwhile');
    assert.equal(heardOf(null, undefined).size, 0);
});

test('a change says whether its resource is reachable, in its state or its config', () => {
    assert.equal(isReachChange({state: {reachable: false}, config: null}), true);
    assert.equal(isReachChange({state: null, config: {reachable: true}}), true);
    assert.equal(isReachChange({state: {on: true, bri: 3}, config: null}), false);
    assert.equal(isReachChange({state: null, config: null}), false);
});

test('the files shown as plans: a link naming a file alone, its name the title, in the links\' order', () => {
    const links = {
        12: {name: 'Upstairs', classid: LINK_CLASSID, links: ['/graphics/home/upstairs']},
        3: {name: 'Ground floor', classid: LINK_CLASSID, links: ['/graphics/home/ground']},
        4: {name: 'lamp', classid: LINK_CLASSID, links: ['/graphics/home/ground/20', '/lights/8']},
        5: {name: 'other class', classid: 1, links: ['/graphics/home/cellar']},
        6: {name: 'again', classid: LINK_CLASSID, links: ['/graphics/home/ground']},
        7: {name: '', classid: LINK_CLASSID, links: ['/graphics/home/attic']},
        8: {name: 'no name', classid: LINK_CLASSID, links: ['/graphics/Bad Name']},
    };
    assert.deepEqual(plansOf(links), [{file: 'home/ground', title: 'Ground floor'}, {file: 'home/attic', title: 'home/attic'},
                                      {file: 'home/upstairs', title: 'Upstairs'}]);
    assert.deepEqual(plansOf(null), []);
    assert.equal(bindingsOf(links, 'home/ground').get('20')[0], '/lights/8', 'a binding still read beside them');
    assert.equal(bindingsOf(links, 'home/ground').size, 1, 'a plan\'s link no binding');
});

test('the plan shown: the one chosen last while it is a plan, else the first, else the shipped one', () => {
    const plans = [{file: 'home/ground', title: 'G'}, {file: 'home/upstairs', title: 'U'}];
    assert.equal(planShown(plans, 'home/upstairs'), 'home/upstairs');
    assert.equal(planShown(plans, 'home/gone'), 'home/ground');
    assert.equal(planShown(plans, ''), 'home/ground');
    assert.equal(planShown([], 'home/upstairs'), DEFAULT_PLAN);
    assert.equal(DEFAULT_PLAN, 'plan/ground');
});

test('a binding of a device: its address kept, then its lights and sensors heard in its place', () => {
    const links = {
        1: {classid: LINK_CLASSID, links: ['/graphics/home/ground/20', '/devices/00:0b:57:ff:fe:13:05:3f']},
        2: {classid: LINK_CLASSID, links: ['/graphics/home/ground/21', '/devices/0x000b57fffe265680', '/lights/9']},
        3: {classid: LINK_CLASSID, links: ['/graphics/home/ground/22', '/devices/not-a-mac', '/groups/3']},
        4: {classid: LINK_CLASSID, links: ['/graphics/home/ground/23', '/devices/00:15:8d:00:01:02:03:04']},
    };
    const known = new Map([
        ['/lights/8', {uniqueid: '00:0b:57:ff:fe:13:05:3f-01'}],
        ['/sensors/4', {uniqueid: '00:0b:57:ff:fe:13:05:3f-01-0b04'}],
        ['/lights/9', {uniqueid: '00:0b:57:ff:fe:26:56:80-0b'}],
        ['/sensors/7', {uniqueid: '00:0b:57:ff:fe:26:56:80-02-0402'}],
    ]);
    const bound = bindingsOf(links, 'home/ground');
    assert.deepEqual(bound.get('20'), ['/devices/00:0b:57:ff:fe:13:05:3f']);
    assert.deepEqual(bound.get('22'), [], 'neither a device of no address nor a group');

    const resolved = withDevices(bound, known);
    assert.deepEqual(resolved.get('20'), ['/lights/8', '/sensors/4'], 'a device\'s light and its sensor');
    assert.deepEqual(resolved.get('21'), ['/lights/9', '/sensors/7'], 'a device by its key too, a resource named twice once');
    assert.deepEqual(resolved.get('23'), [], 'a device not heard yet follows nothing');
    assert.deepEqual(withDevices(bindingsOf({5: {classid: LINK_CLASSID, links: ['/graphics/home/ground/24', '/lights/9']}},
                                            'home/ground'), known).get('24'), ['/lights/9'], 'a light\'s address as before');
});

test('the devices bound on another plan: placed there, so not this plan\'s to list', () => {
    const links = {
        1: {classid: LINK_CLASSID, links: ['/graphics/home/ground/20', '/devices/00:0b:57:ff:fe:13:05:3f']},
        2: {classid: LINK_CLASSID, links: ['/graphics/home/upper/40', '/devices/00:0b:57:ff:fe:26:56:80']},
        3: {classid: LINK_CLASSID, links: ['/graphics/home/upper/41/2', '/lights/9']},
        4: {classid: LINK_CLASSID, links: ['/graphics/home/upper']},
        5: {classid: 1, links: ['/graphics/home/upper/42', '/devices/00:15:8d:00:01:00:00:01']},
    };
    const known = new Map([['/lights/9', {uniqueid: '00:0b:57:ff:fe:c3:11:64-01'}]]);
    assert.deepEqual([...devicesBoundElsewhere(links, 'home/ground', known)].sort(),
                     ['000b57fffe265680', '000b57fffec31164']);
    assert.deepEqual([...devicesBoundElsewhere(links, 'home/upper', known)], ['000b57fffe13053f']);
    assert.equal(devicesBoundElsewhere(null, 'home/ground', known).size, 0);
});

test('the devices this plan\'s pictures follow, a fan drawn as itself among them', () => {
    const known = new Map([['/lights/3', {uniqueid: '00:12:4b:00:00:00:00:03-01'}], ['/sensors/4', {uniqueid: 'nope'}]]);
    const bound = new Map([['30', ['/lights/3']], ['31', ['/sensors/4', '/lights/9']]]);
    assert.deepEqual([...devicesBound(bound, known)], ['00124b0000000003']);
});

test('a picture of a device the plan draws as itself: its first device, never a mark\'s, never a nested instance\'s', () => {
    const known = new Map([['/lights/3', {uniqueid: '00:12:4b:00:00:00:00:03-01'}],
                           ['/sensors/5', {uniqueid: '00:12:4b:00:00:00:00:05-02'}], ['/sensors/4', {uniqueid: 'nope'}]]);
    const bound = new Map([['60', ['/sensors/4', '/lights/3', '/sensors/5']], ['40', ['/lights/3']], ['61/2', ['/lights/3']],
                           ['62', ['/sensors/4']]]);
    const pictures = pictureDevices(bound, new Map([['40', '00124b0000000003']]), known);
    assert.deepEqual([...pictures], [['60', '00124b0000000003']]);
});

test('a vibration sensor\'s orientation, one array, as three inputs a graphic takes', () => {
    const inputs = inputsOfResource({state: {orientation: [12, 1003, -4], vibration: false}});
    assert.equal(inputs['state/orientation_x'], 12);
    assert.equal(inputs['state/orientation_y'], 1003);
    assert.equal(inputs['state/orientation_z'], -4);
    assert.equal(inputs['state/vibration'], false);
    assert.equal(inputsOfResource({state: {orientation: [1, 2]}})['state/orientation_x'], undefined, 'not of two');
});
