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
import {BACKOFF_MS, ChangeStream, LINK_CLASSID, bindingsOf, callsOf, changeOf, graphicOf, inputsOf, isGraphicName, isLit, planFiles,
        roomFacts, roomParts, summaryOf, isSwitchable, withChange} from '../js/plan.js';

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

test('a change of legacy\'s stream, laid over what was heard', () => {
    assert.deepEqual(changeOf({t: 'event', e: 'changed', r: 'sensors', id: '6', state: {presence: true}}),
                     {address: '/sensors/6', state: {presence: true}, config: null});
    assert.equal(changeOf({t: 'event', e: 'changed', r: 'groups', id: '1', state: {}}), null);
    assert.equal(changeOf({t: 'event', e: 'added', r: 'lights', id: '1'}), null);
    assert.equal(changeOf({t: 'event', e: 'changed', r: 'lights', id: '../1'}), null);
    assert.deepEqual(withChange({name: 'A', state: {on: true, bri: 3}}, {state: {bri: 9}, config: null}),
                     {name: 'A', state: {on: true, bri: 9}, config: undefined});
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
                                     onGraphic: (name) => graphics.push(name)});
    stream.start();
    sockets[0].onopen();
    assert.deepEqual(sentTexts, ['{"graphics": true}'], 'the socket asks for the graphic files\' changes');
    sockets[0].onmessage({data: '{"t":"event","e":"changed","r":"graphics","id":"plan/ground","hash":"ab"}'});
    assert.deepEqual(graphics, ['plan/ground']);
    sockets[0].onmessage({data: '{"t":"event","e":"changed","r":"lights","id":"8","state":{"on":false}}'});
    sockets[0].onmessage({data: 'not json'});
    assert.deepEqual(changes, [{address: '/lights/8', state: {on: false}, config: null}]);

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
});

test('a mark says its device\'s name and state in the map\'s words, the values it reads alone', () => {
    const known = new Map([
        ['/sensors/12', {name: 'LightLevel 12', state: {lux: 191, dark: false, lightlevel: 22000}}],
        ['/sensors/6', {name: 'Presence 6', state: {presence: false}, config: {battery: 9, on: true, reachable: true}}],
        ['/sensors/30', {name: 'Leak 30', state: {water: true}}],
        ['/lights/5', {name: 'Light 5', state: {on: true, bri: 122, ct: 370, colormode: 'ct', reachable: true}}],
    ]);
    assert.deepEqual(summaryOf(['/sensors/12'], known), {name: 'LightLevel 12', state: '191 lx', attention: false},
                     'its dark flag and raw level left out');
    assert.deepEqual(summaryOf(['/lights/5'], known), {name: 'Light 5', state: 'on · 48 %', attention: false});
    assert.deepEqual(summaryOf(['/sensors/30'], known), {name: 'Leak 30', state: 'water', attention: true},
                     'an alarm gone off asks to be looked at');
    assert.equal(summaryOf(['/lights/99'], known), null, 'none heard: nothing said');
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
});

test('a room\'s devices said together: its lights on, a plug not one, the mean climate, someone there, open', () => {
    const known = new Map([
        ['/lights/1', {type: 'Extended color light', state: {on: true, bri: 200}}],
        ['/lights/2', {type: 'Color temperature light', state: {on: false}}],
        ['/lights/3', {type: 'On/Off plug-in unit', state: {on: true}}],
        ['/lights/4', {type: 'Range extender', state: {}}],
        ['/sensors/5', {state: {temperature: 2040, humidity: 6150}}],
        ['/sensors/6', {state: {temperature: 2000, presence: true}}],
        ['/sensors/7', {state: {open: false}}],
    ]);
    const facts = roomFacts([['/lights/1'], ['/lights/2'], ['/lights/3'], ['/lights/4'], ['/sensors/5'], ['/sensors/6', '/sensors/5'],
                             ['/sensors/7'], ['/sensors/99']], known);
    assert.deepEqual(facts, {lights: 2, on: 1, temperature: 2020, humidity: 6150, presence: true, open: false});
    assert.deepEqual(roomParts(facts, 8, false), ['1 of 2 lights on', '20.2 °C', '62 %', 'presence']);
    assert.deepEqual(roomParts(facts, 8, true), ['8 devices', '1 of 2 lights on'], 'of all the rooms: no mean climate');

    const quiet = roomFacts([['/lights/2'], ['/sensors/7']], new Map([...known, ['/sensors/7', {state: {open: true}}]]));
    assert.deepEqual(roomParts(quiet, 2, false), ['lights off', 'open']);
    assert.deepEqual(roomParts(roomFacts([['/lights/4']], known), 1, false), ['1 device'], 'nothing said: counted');
    assert.deepEqual(roomParts(roomFacts([], known), 0, false), ['no devices']);
});

test('a mark is lit while its light or plug is on or someone is there', () => {
    const known = new Map([['/lights/1', {state: {on: false}}], ['/lights/3', {state: {on: true}}],
                           ['/sensors/6', {state: {presence: true}}], ['/sensors/5', {state: {temperature: 2000}}]]);
    assert.equal(isLit(['/lights/1'], known), false);
    assert.equal(isLit(['/lights/3'], known), true);
    assert.equal(isLit(['/sensors/6'], known), true);
    assert.equal(isLit(['/sensors/5', '/sensors/99'], known), false);
});
