/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* The Plan page's drawing: a plan's file painted on a canvas, each instance moving with
   the inputs it is given.

   The canvas fills its frame and the window's height below it, on the page's own ground,
   and a camera (camera.js) says where the plan is seen from: all of it at first, kept so as
   the canvas resizes until it is moved. A drag on the plan's ground moves it, a pinch or a
   mouse's wheel zooms about the pointer, two fingers on a trackpad move it, a double click
   on the ground goes closer, and so do the arrow keys, plus, minus and 0 on the canvas; two
   pointers pinch on a touch screen. The camera's centre is held to the plan and every
   mark's place, so a mark pinned far off the floor is reached; its zoom and all the rooms
   shown are the plan's alone. The view's controls over its corner show all the rooms,
   toggle the names and zoom; a room's row in the list beside the plan (plan-rooms.js) eases
   the plan to that room, and the room most in view is marked there. A device's mark, an
   instance of a `mark/` file, is drawn at a fixed size on the screen however close the plan
   is, as the map's nodes are, its name and its state at fixed sizes close under what its
   glyph paints at rest, or, where they would cover another mark or another label or leave
   the canvas, beside or above all it can paint; a room's name, its tag, a caps label in the
   corner of what is seen of it. A line of no width is a pixel wide.

   A mark the page names draggable, a device's, is moved by a press held and dragged past
   DRAG_PX: it follows the pointer and is handed to onPlace where it is dropped, in the
   plan's frame, and a drag is no click. The page says where marks are in place of their
   files' points (setPlaces).

   The devices not on the plan the page names (setUnplaced) are rows above the rooms'. One
   dragged from there and dropped on the canvas, where nothing over it takes the pointer,
   is handed to onPin with the plan's point under the drop, onPin saying whether it was
   placed; dropped anywhere else, nothing is. Enter on one hands it to onPin with the point
   the view is centred on, or will be once it has eased there. What was placed is said to a
   screen reader (announce). The page's plan with marks added or taken away, its file the
   same, is drawn on as it was (extend).

   A mark whose device does not answer, as its label says (setLabels), is drawn in the
   faint ink, its name too, and its state in the error's red.

   A press on a mark's name, on a mark that takes no gesture of its own, or on a picture of
   a device the page names (setPictures), chooses it,
   onSelect told its chain, and the chosen mark's label is set in ink, its words in the
   page's colour, the mark ringed while it says none; a press beside the marks lets it
   go, onSelect told null, as Escape does. The names are shown or hidden (setNames, or the
   toggle, onNames told), the state moving up to the mark as they go, eased, at once with
   reduced motion asked for, as the camera's moves are.

   The APS events the page hands on, from one mark to another, are played as the map plays
   them, in the order of their time a moment late (aps.js): a dot from the source's mark to
   the destination's, whose ring flashes as it lands, red when it was not delivered; an
   event of one mark alone, a group's or one whose other end has no mark, flashes that
   mark. With reduced motion asked for, nothing travels: the ring lights.

   The instances are played as grph-play.js plays a graphic: a frame while something
   moves, nothing eased or turning with reduced motion asked for, the page's own colours;
   the theme changed, the rooms drawn small are drawn again at once, as they are when the
   page is shown. While the page reads a plan's files (setLoading), the picture stays as it
   was and, once that takes longer than LOADING_MS, a thin line runs along the plan's top
   edge, a quick read showing none.
   A press, a release, a click, the pointer entering or leaving what an instance painted
   is given to the instance's symbol as its HITS say; the events it sends are handed to
   onEvent with the instance's chain, and whether a gesture sent them. What the canvas
   shows a screen reader does not see is said beside it, in a list that comes into sight
   when a key's focus is in it. */

import {h, keyed, setClass, setText, svg} from '../dom.js';
import {ENUMS} from '../grph.js';
import {createRunner, multiply, pose} from '../grph-pose.js';
import {boundsOf, fit, hitTest, mutedTheme, paint, pathOf, runsBy} from '../grph-paint.js';
import {createPlayer} from '../grph-play.js';
import {Playback} from '../aps.js';
import {between, boxWith, clampCamera, fitCamera, mostSeen, panBy, planPointAt, seenBox, viewOf, wheelKind, wheelPixels,
        zoomAt, zoomFactor} from '../camera.js';
import * as roomList from './plan-rooms.js';

const PAD = 24;                         /* px around the plan fitted whole */
const ROOM_PAD = 40;                    /* px around a room shown */
const BELOW = 8;                        /* px left free under the page's end in the window */
const MIN_HEIGHT = 260;                 /* px: no smaller on a short window */
const CAMERA_MS = 360;                  /* the plan eased to a room, to all of them, by a step */
const ZOOM_STEP = 1.5;                  /* a key's or a button's zoom */
const PAN_STEP = 0.15;                  /* an arrow key's move, of the canvas's shorter side */
const ROOM_ZOOM = 1.25;                 /* closer than this to all of them, a room is in view */
const WALL_UNITS = 150;                 /* around a room drawn small: its walls */
const NAME_INSET = 0.06;                /* a room's name set in from its box's corner, of its smaller side */
const RAIL_MS = 250;                    /* the rooms drawn small again at most this often */
const ALL = 'all';                      /* the rooms' row of all of them */
const ICONS = {
    fit: 'M2.5 6V2.5H6M10 2.5h3.5V6M13.5 10v3.5H10M6 13.5H2.5V10',
    out: 'M3.5 8h9',
    in: 'M3.5 8h9M8 3.5v9',
};
const MARK_PX = 12;                     /* a mark's radius on the screen */
const MARK_UNITS = 100;                 /* its radius in its file, 10 mm */
const LABEL_GAP = 5;                  /* px from a glyph at rest to its label under it */
const SIDE_GAP = 6;                     /* px from all a mark can paint to its label beside or above it */
const CHIP_PX = 4;                      /* px of ink around the chosen label's words */
const NAMES = {'mark/gateway': 'Coordinator'};  /* a mark no device's state labels */
const DRAG_PX = 4;                      /* a press that moves less is a click */
const TRAVEL_MS = 700;                  /* a packet along its way, as on the map */
const RING_MS = 700;                    /* a landing's ring */
const DOT_PX = 3;                       /* a packet, as the map's */
const NAMES_MS = 220;                   /* the names going or coming, the state moving with them */
const NAME_PX = 15;                     /* the state's line below the name's */
const LINE_PX = 14;                     /* a label's last line */
const LOADING_MS = 150;                 /* a read of the files shorter than this shows no sign */

export function create(root, {onEvent, onPlace, onPin, onSelect, onNames, onPlan, reducedMotion}) {
    const canvas = h('canvas', {class: 'plan-canvas', role: 'img', tabindex: '0',
                                'aria-label': 'Floor plan. Arrow keys move it, plus and minus zoom, 0 shows every room.'});
    /* a control's face: an icon, or the names' letters */
    const control = (label, icon, onClick) => {
        const face = icon === 'names' ? h('span', {class: 'plan-control-text', 'aria-hidden': 'true'}, 'Aa') :
            svg('svg', {viewBox: '0 0 16 16', 'aria-hidden': 'true'}, svg('path', {d: ICONS[icon]}));
        const button = h('button', {type: 'button', class: 'plan-control', 'aria-label': label, title: label}, face);
        button.addEventListener('click', onClick);
        return button;
    };
    const namesButton = control('Names', 'names', () => {
        setNames(!namesShown);
        if (onNames)
            onNames(namesShown);
    });
    const controls = h('div', {class: 'plan-controls', role: 'group', 'aria-label': 'Plan view'},
                       h('div', {class: 'plan-control-group'}, control('Show all rooms', 'fit', () => fitAll()), namesButton),
                       h('div', {class: 'plan-control-group'}, control('Zoom out', 'out', () => zoomBy(1 / ZOOM_STEP)),
                         control('Zoom in', 'in', () => zoomBy(ZOOM_STEP))));
    const loadingLine = h('div', {class: 'plan-loading', 'aria-hidden': 'true', hidden: true});
    const frameBox = h('div', {class: 'plan-frame'}, canvas, controls, loadingLine);
    const says = h('ul', {class: 'plan-says', 'aria-label': 'On the plan'});
    const note = h('p', {class: 'plan-note', role: 'status', hidden: true});
    const rail = roomList.create({
        onPick: (key) => (key === ALL ? fitAll() : showRoom(key)),
        canDrop: (x, y) => dropPoint(x, y) !== null,
        onDrop(key, x, y) {
            const point = dropPoint(x, y);
            return Boolean(point && onPin && onPin(key, point));
        },
        onPlace(key) {
            if (camera && onPin)
                onPin(key, [aim().cx, aim().cy]);
        },
        onLeave: () => canvas.focus({preventScroll: true}),
    });
    const panel = h('aside', {class: 'net-panel plan-panel', 'aria-label': 'Plan details'});
    const side = h('div', {class: 'plan-side'}, panel);
    const figure = h('div', {class: 'plan-figure'}, frameBox, side);
    /* the plans to choose among, shown when there are two or more */
    const planPicker = h('select', {class: 'field plan-picker', 'aria-label': 'Plan'});
    const planLabel = h('label', {class: 'plan-pick', hidden: true}, h('span', {class: 'visually-hidden'}, 'Plan'), planPicker);
    planPicker.addEventListener('change', () => {
        if (onPlan)
            onPlan(planPicker.value);
    });
    const layout = h('div', {class: 'plan-body'}, h('div', {class: 'plan-rail'}, planLabel, ...rail.elements), figure);
    side.inert = true;
    root.append(note, layout, says);
    namesButton.setAttribute('aria-pressed', 'true');

    const ctx = canvas.getContext('2d');
    let doc = null;
    let resolve = null;
    let ops = [];
    let box = null;
    let view = null;
    let shown = true;
    let width = 0;                      /* the canvas's size in CSS pixels */
    let height = 0;
    let camera = null;                  /* where the plan is seen from, in CSS pixels (camera.js) */
    let fitScale = 1;                   /* the camera's scale that shows the whole plan */
    let isFitted = true;                /* the whole plan shown, and kept so as the canvas resizes */
    let flight = null;                  /* {from, to, at}: the camera eased to another */
    let rooms = [];                     /* {key, name, box, op}: each room's floor, as the plan was posed */
    let railTimer = 0;
    let lastWheel = null;               /* {kind, at}: the wheel's gesture under way */
    let gesturePinch = null;            /* {camera, x, y}: a trackpad's pinch as Safari tells it */
    const pointers = new Map();         /* the pointers down on the canvas, by id: their points on it */
    let pan = null;                     /* {x, y, camera, isMoving}: a press on the plan's ground */
    let pointerPinch = null;            /* {distance, middle, camera}: two pointers down */
    let isPinchEnding = false;          /* a pinch until every pointer is up: no click, no pan */
    let hovered = null;
    let pressed = null;
    let marks = new Map();              /* each mark's chain, '17/4', → its instance, as the last pose met them */
    let shapes = new Map();             /* a mark's file → {rest, reach}, as shapeOf found them */
    let labels = new Map();             /* a mark's chain → {name, state, attention, isLit, isUnreachable} */
    let places = new Map();             /* a mark's chain → its point in place of its file's, as the page says */
    let draggable = new Set();          /* the chains of the marks a drag moves */
    let pictures = new Set();           /* the chains of the pictures of a device a press chooses */
    let drag = null;                    /* {key, x, y, at, isMoving}: a press on a draggable mark */
    let selected = null;                /* the chosen mark's chain */
    let labelBoxes = new Map();         /* a mark's chain → its label's box on the canvas, [x0, y0, x1, y1] */
    let namesShown = true;
    let namesAt = -1e9;                 /* when the names last went or came */
    const playback = new Playback();
    let flights = [];                   /* {from, to, startAt, isOk}: packets under way, to null for a flash alone */
    let rings = [];                     /* {key, at, isOk}: landings flashing */
    let playTimer = 0;
    let ratio = window.devicePixelRatio || 1;   /* the backing store's, as size() made it */
    let loadingTimer = 0;

    const player = createPlayer({canvas, themeRoot: root, hairline: () => ratio, reducedMotion, draw: frame, onEvent,
                                 onTheme: railNow});
    const still = player.still;
    const request = player.request;
    const runnerFor = player.runnerFor;

    /* The canvas as wide as its frame and as tall as the window leaves below it, in device
       pixels at the window's ratio now; the whole plan fitted while it was, else the camera
       kept where it looks. */
    function size() {
        if (!box || frameBox.clientWidth === 0)
            return;

        ratio = window.devicePixelRatio || 1;
        player.readTheme();

        const r = ratio;
        /* the window's height less what is above the frame and what the page has below the
           plan's row; a panel taller than the plan beside it scrolls rather than shrink it */
        const frame = frameBox.getBoundingClientRect();
        const below = Math.max(0, document.body.getBoundingClientRect().bottom - layout.getBoundingClientRect().bottom);
        width = Math.max(1, frameBox.clientWidth);
        height = Math.round(Math.max(MIN_HEIGHT, window.innerHeight - (frame.top + window.scrollY) - below - BELOW));
        canvas.style.width = width + 'px';
        canvas.style.height = height + 'px';
        canvas.width = Math.round(width * r);
        canvas.height = Math.round(height * r);
        layout.style.setProperty('--plan-height', height + 'px');

        const whole = fitCamera(box, width, height, PAD);
        fitScale = whole.s;
        camera = !camera || isFitted ? whole : clampCamera(camera, reach(), fitScale);
        setView();
        railSoon();
    }

    /* Where the camera may look: the plan and every mark's place, so a device pinned far off
       its floor can still be reached; the zoom is still held by the plan's fit. */
    function reach() {
        return boxWith(box, places.values());
    }

    function setView() {
        view = viewOf({s: camera.s * ratio, cx: camera.cx, cy: camera.cy}, canvas.width, canvas.height);
        showCurrentRoom();
    }

    /* The camera moved to next, held to its limits, eased there when asked and motion is not
       reduced. */
    function moveTo(next, isEased) {
        if (!camera)
            return;

        const target = clampCamera(next, reach(), fitScale);
        isFitted = false;

        if (isEased && !still()) {
            flight = {from: camera, to: target, at: performance.now()};
        } else {
            flight = null;
            camera = target;
            setView();
        }

        request();
    }

    function fitAll() {
        if (!box)
            return;
        moveTo(fitCamera(box, width, height, PAD), true);
        isFitted = true;
    }

    /* Where the camera goes: where its flight lands, else where it is; a step eased on from
       there, so steps taken quickly add up. */
    function aim() {
        return flight ? flight.to : camera;
    }

    /* The flight stopped where it is now. */
    function land() {
        flight = null;
    }

    function zoomBy(factor) {
        if (camera)
            moveTo(zoomAt(aim(), factor, width / 2, height / 2, width, height), true);
    }

    function showRoom(key) {
        const room = rooms.find((r) => r.key === key);
        if (room)
            moveTo(fitCamera(room.box, width, height, ROOM_PAD), true);
    }

    /* The camera's flight a frame on. */
    function fly(now) {
        if (!flight)
            return;

        const k = Math.min(1, (now - flight.at) / CAMERA_MS);
        camera = between(flight.from, flight.to, 1 - Math.pow(1 - k, 3));
        if (k >= 1)
            flight = null;
        setView();
    }

    /* Each room's floor: a path tagged room, its box in the plan's frame. */
    function findRooms(drawn) {
        const found = doc.tags.filter((t) => t.key === 'room').map((tag) => {
            const op = drawn.find((o) => o.kind === 'path' && o.id === tag.object && o.instance.length === 0);
            return op ? {key: String(tag.object), name: tag.value, box: boundsOf([op]), op} : null;
        }).filter((room) => room && room.box);
        /* the plan's own words, where it writes them: a room it names needs no name of ours */
        const words = drawn.filter((o) => o.kind === 'text' && o.instance.length === 0)
            .map((o) => [o.matrix[0] * o.x + o.matrix[2] * o.y + o.matrix[4], o.matrix[1] * o.x + o.matrix[3] * o.y + o.matrix[5]]);

        for (const room of found) {
            room.isNamed = words.some((point) => isOnFloor(room, point));
            room.corner = nameCorner(room);
        }

        return found;
    }

    /* Whether a point of the plan's frame is on a room's floor. */
    function isOnFloor(room, point) {
        const m = room.op.matrix;
        ctx.save();
        ctx.setTransform(m[0], m[1], m[2], m[3], m[4], m[5]);
        const isIn = ctx.isPointInPath(pathOf(room.op.segments, true), point[0], point[1]);
        ctx.restore();
        return isIn;
    }

    /* Where a room's name goes: the first corner of its box, set in, that is on its floor,
       {at, isRight}; null when none is, as in a room of a shape no corner of its box is in. */
    function nameCorner(room) {
        const [x0, y0, x1, y1] = room.box;
        const d = Math.min(x1 - x0, y1 - y0) * NAME_INSET;
        const corners = [[[x0 + d, y0 + d], false], [[x1 - d, y0 + d], true], [[x0 + d, y1 - d], false],
                         [[x1 - d, y1 - d], true]];
        const corner = corners.find(([point]) => isOnFloor(room, point));
        return corner ? {at: corner[0], isRight: corner[1]} : null;
    }

    /* The room whose floor holds a point of the plan's frame, the smallest of those that do;
       null for none. */
    function roomOf(point) {
        let found = null;

        for (const room of rooms) {
            const m = room.op.matrix;
            const area = (b) => (b[2] - b[0]) * (b[3] - b[1]);
            ctx.save();
            ctx.setTransform(m[0], m[1], m[2], m[3], m[4], m[5]);
            const isIn = ctx.isPointInPath(pathOf(room.op.segments, true), point[0], point[1]);
            ctx.restore();
            if (isIn && (!found || area(room.box) < area(found.box)))
                found = room;
        }

        return found;
    }

    /* The room most in view marked in the rooms' list; all of them while the plan is seen
       about whole. */
    function showCurrentRoom() {
        let key = ALL;

        if (camera && camera.s > fitScale * ROOM_ZOOM) {
            const i = mostSeen(rooms.map((r) => r.box), seenBox(camera, width, height));
            if (i >= 0)
                key = rooms[i].key;
        }

        rail.setCurrent(key);
    }

    /* The rooms drawn small again at once, as with another theme, none then waiting. */
    function railNow() {
        clearTimeout(railTimer);
        railTimer = 0;
        drawRail();
    }

    /* The rooms drawn small again soon, at most every RAIL_MS. */
    function railSoon() {
        if (railTimer)
            return;
        railTimer = setTimeout(() => {
            railTimer = 0;
            drawRail();
        }, RAIL_MS);
    }

    /* Each room's row, all of them first, its picture's dots the marks whose places its
       floor holds. */
    function drawRail() {
        if (!doc || ops.length === 0 || !shown)
            return;

        const at = markPlaces(ops);
        const held = new Map([[ALL, [...at.keys()]], ...rooms.map((room) => [room.key, []])]);

        for (const [key, p] of at) {
            const room = roomOf(p);
            if (room)
                held.get(room.key).push(key);
        }

        const rows = [{key: ALL, name: 'All rooms', box}, ...rooms];
        rail.draw(rows.map((row) => ({key: row.key, name: row.name})),
                  (key, thumb) => paintThumb(rows.find((row) => row.key === key).box, held.get(key), at, thumb));
    }

    /* A room drawn small: the plan about its box, its walls with it, set to the left as the
       words under it are, and a dot for each of its devices, amber while it is lit, a ring
       of the faint ink and nothing in it while it does not answer. */
    function paintThumb(b, keys, at, thumb) {
        const r = ratio;
        const theme = player.theme;
        const w = thumb.clientWidth;
        const hgt = thumb.clientHeight;
        if (!w || !hgt)
            return;

        thumb.width = Math.round(w * r);
        thumb.height = Math.round(hgt * r);
        const t = thumb.getContext('2d');
        const v = fit([b[0] - WALL_UNITS, b[1] - WALL_UNITS, b[2] + WALL_UNITS, b[3] + WALL_UNITS], thumb.width, thumb.height, 2 * r);
        v[4] = 2 * r - (b[0] - WALL_UNITS) * v[0];
        t.setTransform(1, 0, 0, 1, 0, 0);
        t.clearRect(0, 0, thumb.width, thumb.height);
        paint(t, ops.filter((op) => !markOf(op)), v, theme);

        t.setTransform(1, 0, 0, 1, 0, 0);
        for (const key of keys) {
            const p = at.get(key);
            const label = labels.get(key);
            const isLit = Boolean(label && label.isLit);
            const isUnreachable = Boolean(label && label.isUnreachable);
            t.beginPath();
            t.arc(v[0] * p[0] + v[4], v[3] * p[1] + v[5], (isLit ? 3 : 2.25) * r, 0, 2 * Math.PI);
            if (!isUnreachable) {
                t.fillStyle = isLit ? theme.colours[5] : theme.colours[4];
                t.fill();
            }
            t.lineWidth = r;
            t.strokeStyle = isLit ? theme.colours[7] : isUnreachable ? theme.faint : theme.colours[2];
            t.stroke();
        }
    }

    /* A mark, at any depth, at its file's point and at the scale that keeps it MARK_PX on the
       screen however the frames around it scale; any other instance as its file says. Each
       mark met is noted. */
    function place(chain, item) {
        if (!item.file.startsWith('mark/'))
            return null;

        const key = chain.join('/');
        marks.set(key, item);
        return view ? {at: places.get(key), scale: MARK_PX * ratio / (view[0] * MARK_UNITS)} : null;
    }

    /* The chain of the mark an op was drawn through, or null. */
    function markOf(op) {
        for (let n = op.instance.length; n > 0; n--) {
            const key = op.instance.slice(0, n).join('/');
            if (marks.has(key))
                return key;
        }
        return null;
    }

    /* The plan's bounds, its marks left out: they keep their size, so the plan alone is fitted. */
    function planBounds(drawn) {
        return boundsOf(drawn.filter((op) => !markOf(op)));
    }

    /* Each mark's frame in the plan's: the frame of the first thing it painted. */
    function markFrames(drawn) {
        const frames = new Map();
        for (const op of drawn) {
            const key = markOf(op);
            if (key && !frames.has(key) && op.instance.join('/') === key)
                frames.set(key, op.matrix);
        }
        return frames;
    }

    /* Where each mark is in the plan's frame: the origin of what it painted. */
    function markPlaces(drawn) {
        return new Map([...markFrames(drawn)].map(([key, m]) => [key, [m[4], m[5]]]));
    }

    /* What a mark's file paints in its own frame: `rest` its glyph's box as its inputs
       start, what is faded out left out; `reach` the box of all it can paint, its inputs at
       their most; a mark's whole box when its file is not found. */
    function shapeOf(item) {
        if (shapes.has(item.file))
            return shapes.get(item.file);

        const d = resolve && resolve(item.file);
        if (!d)
            return {rest: [-MARK_UNITS, -MARK_UNITS, MARK_UNITS, MARK_UNITS], reach: [-MARK_UNITS, -MARK_UNITS, MARK_UNITS, MARK_UNITS]};

        const symbol = item.symbolName ? d.symbols.find((s) => s.name === item.symbolName) : null;
        const posed = (isAtMost) => {
            const runner = symbol ? createRunner(d, symbol, 0) : null;
            for (const input of isAtMost && symbol ? symbol.inputs : []) {
                const kind = ENUMS.inputKind[input.kind];
                if (kind === 'bool' || kind === 'number')
                    runner.setInput(input.name, input.max, 0);
            }
            return pose(d, symbol ? {symbol} : {drawing: true}, runner, 0, {resolve});
        };
        const rest = boundsOf(posed(false).filter((op) => op.opacity > 0)) || [0, 0, 0, 0];
        const most = boundsOf(posed(true)) || rest;
        const shape = {rest, reach: [Math.min(rest[0], most[0]), Math.min(rest[1], most[1]),
                                     Math.max(rest[2], most[2]), Math.max(rest[3], most[3])]};
        shapes.set(item.file, shape);
        return shape;
    }

    /* A box of a frame's on the canvas: [x0, y0, x1, y1] about its corners placed by m. */
    function boxOn(m, b) {
        const xs = [];
        const ys = [];
        for (const [x, y] of [[b[0], b[1]], [b[2], b[1]], [b[0], b[3]], [b[2], b[3]]]) {
            xs.push(m[0] * x + m[2] * y + m[4]);
            ys.push(m[1] * x + m[3] * y + m[5]);
        }
        return [Math.min(...xs), Math.min(...ys), Math.max(...xs), Math.max(...ys)];
    }

    function overlaps(a, b) {
        return a[0] < b[2] && b[0] < a[2] && a[1] < b[3] && b[1] < a[3];
    }

    /* Where a label of `size`, [w, h], goes by its mark: under its glyph at rest, centred on
       its origin; else to the right of all it can paint, to its left, or above it; the
       first that covers nothing `taken` and stays on the canvas, under it when none does.
       {side, box}, the box as the label stands with its name shown. */
    function placeLabel(mark, size, taken) {
        const r = ratio;
        const [w, hgt] = size;
        const {x, glyph, reach} = mark;
        const middle = (glyph[1] + glyph[3]) / 2;
        const below = glyph[3] + LABEL_GAP * r;
        const above = reach[1] - SIDE_GAP * r;
        const spots = [
            {side: 'below', box: [x - w / 2, below, x + w / 2, below + hgt]},
            {side: 'right', box: [reach[2] + SIDE_GAP * r, middle - hgt / 2, reach[2] + SIDE_GAP * r + w, middle + hgt / 2]},
            {side: 'left', box: [reach[0] - SIDE_GAP * r - w, middle - hgt / 2, reach[0] - SIDE_GAP * r, middle + hgt / 2]},
            {side: 'above', box: [x - w / 2, above - hgt, x + w / 2, above]},
        ];
        const fits = (b) => b[0] >= 0 && b[1] >= 0 && b[2] <= canvas.width && b[3] <= canvas.height &&
            !taken.some((t) => overlaps(b, t));

        return spots.find((s) => fits(s.box)) || spots[0];
    }

    function onScreen(p) {
        return [view[0] * p[0] + view[2] * p[1] + view[4], view[1] * p[0] + view[3] * p[1] + view[5]];
    }

    /* Text knocked out of what is under it by the page's colour, so it reads over a wall. */
    function knockout(text, x, y) {
        const theme = player.theme;
        ctx.lineWidth = 3 * ratio;
        ctx.lineJoin = 'round';
        ctx.strokeStyle = theme.colours[4];
        ctx.strokeText(text, x, y);
        ctx.fillText(text, x, y);
    }

    /* The chosen mark ringed about its glyph's box on the canvas, while it says nothing. */
    function ring(glyph) {
        ctx.beginPath();
        ctx.arc((glyph[0] + glyph[2]) / 2, (glyph[1] + glyph[3]) / 2,
                Math.max(glyph[2] - glyph[0], glyph[3] - glyph[1]) / 2 + 2 * ratio, 0, 2 * Math.PI);
        ctx.lineWidth = 1.5 * ratio;
        ctx.strokeStyle = player.theme.colours[1];
        ctx.stroke();
    }

    function ease(k) {
        return k < 0.5 ? 2 * k * k : 1 - 2 * (1 - k) * (1 - k);
    }

    /* How far the names are shown, 0 to 1, as they go or come. */
    function namesShare(now) {
        const e = ease(still() ? 1 : Math.min(1, Math.max(0, (now - namesAt) / NAMES_MS)));
        return namesShown ? e : 1 - e;
    }

    /* The names shown or hidden, eased, the toggle pressed while they are. */
    function setNames(isShown) {
        namesButton.setAttribute('aria-pressed', String(isShown));
        if (isShown === namesShown)
            return;
        const now = performance.now();
        /* turned back midway: from where it is, the ease undone to the time it stands for */
        const s = isShown ? namesShare(now) : 1 - namesShare(now);
        const k = s < 0.5 ? Math.sqrt(s / 2) : 1 - Math.sqrt((1 - s) / 2);
        namesShown = isShown;
        namesAt = now - k * NAMES_MS;
        request();
    }

    /* Each mark's name and state where placeLabel puts them, a state that asks to be looked
       at in ochre and bold, as the map's, a device that does not answer named in the faint
       ink and its state, "unreachable", in the error's red, the state moving up to the mark
       as the names go;
       the chosen mark's label set in ink, the mark ringed while it says nothing; each room's
       name in its corner. Each label's box kept, for a press to find. */
    function drawLabels(drawn, now) {
        const theme = player.theme;
        const r = ratio;
        const shown = namesShare(now);
        const nameFont = `600 ${12 * r}px ${theme.font}`;
        const stateFont = (label) => `${label.attention ? 700 : 500} ${11 * r}px ${theme.font}`;

        ctx.setTransform(1, 0, 0, 1, 0, 0);
        ctx.textBaseline = 'top';
        labelBoxes = new Map();

        const found = [];
        for (const [key, m] of markFrames(drawn)) {
            const item = marks.get(key);
            const shape = shapeOf(item);
            const s = multiply(view, m);
            found.push({key, item, x: s[4], glyph: boxOn(s, shape.rest), reach: boxOn(s, shape.reach)});
        }

        /* the labels placed in turn, each kept off every mark and the labels before it */
        const taken = found.map((mark) => mark.reach);

        for (const mark of found) {
            const {key, item, glyph} = mark;
            const label = labels.get(key) || (NAMES[item.file] && {name: NAMES[item.file], state: '', attention: false});
            const isChosen = key === selected;

            if (!label) {
                if (isChosen)
                    ring(glyph);
                continue;
            }

            ctx.font = nameFont;
            const nameWidth = ctx.measureText(label.name).width;
            ctx.font = stateFont(label);
            const stateWidth = label.state ? ctx.measureText(label.state).width : 0;
            const spot = placeLabel(mark, [Math.max(nameWidth, stateWidth), (label.state ? NAME_PX + LINE_PX : LINE_PX) * r],
                                    taken);
            taken.push(spot.box);

            /* the label as it stands now, its name going or coming */
            const step = NAME_PX * r * shown;
            const height = label.state ? step + LINE_PX * r : LINE_PX * r * shown;
            const width = Math.max(nameWidth * shown, stateWidth);
            const b = spot.box;
            const top = spot.side === 'below' ? b[1] : spot.side === 'above' ? b[3] - height : (b[1] + b[3]) / 2 - height / 2;
            const align = spot.side === 'right' ? 'left' : spot.side === 'left' ? 'right' : 'center';
            const x = spot.side === 'right' ? b[0] : spot.side === 'left' ? b[2] : mark.x;
            const x0 = align === 'left' ? x : align === 'right' ? x - width : x - width / 2;

            if (width <= 0 || height <= 0) {
                if (isChosen)
                    ring(glyph);
                continue;
            }

            const words = (text, colour, y) => {
                ctx.fillStyle = isChosen ? theme.colours[4] : colour;
                if (isChosen)
                    ctx.fillText(text, x, y);
                else
                    knockout(text, x, y);
            };

            if (isChosen) {
                const c = CHIP_PX * r;
                ctx.beginPath();
                if (ctx.roundRect)
                    ctx.roundRect(x0 - 1.5 * c, top - 0.75 * c, width + 3 * c, height + 1.25 * c, c);
                else
                    ctx.rect(x0 - 1.5 * c, top - 0.75 * c, width + 3 * c, height + 1.25 * c);
                ctx.fillStyle = theme.colours[1];
                ctx.fill();
            }

            ctx.textAlign = align;
            if (shown > 0) {
                ctx.font = nameFont;
                ctx.globalAlpha = shown;
                words(label.name, label.isUnreachable ? theme.faint : theme.colours[1], top);
                ctx.globalAlpha = 1;
            }
            if (label.state) {
                ctx.font = stateFont(label);
                words(label.state, label.isUnreachable ? theme.colours[8] : label.attention ? theme.colours[7] : theme.colours[2],
                      top + step);
            }

            const pad = (isChosen ? 1.5 * CHIP_PX : 3) * r;
            labelBoxes.set(key, [x0 - pad, top - pad, x0 + width + pad, top + height + pad]);
        }

        ctx.textAlign = 'left';
        ctx.font = `600 ${12 * r}px ${theme.mono}`;
        ctx.fillStyle = theme.faint;
        if ('letterSpacing' in ctx)
            ctx.letterSpacing = `${0.08 * 12 * r}px`;

        /* a room's name in the corner of what is seen of it, none where too little is, nor
           where the plan names the room itself; a room whose box's top left is off its floor
           named at another corner that is on it */
        for (const room of rooms) {
            if (room.isNamed || !room.corner)
                continue;

            const text = room.name.toUpperCase();
            const width = ctx.measureText(text).width;
            const [x0, y0] = onScreen([room.box[0], room.box[1]]);
            const [x1, y1] = onScreen([room.box[2], room.box[3]]);
            const [cx, cy] = onScreen(room.corner.at);
            const isTopLeft = cx - x0 < (x1 - x0) / 2 && cy - y0 < (y1 - y0) / 2;
            let x = isTopLeft ? Math.max(x0, 0) + 14 * r : cx;
            let y = isTopLeft ? Math.max(y0, 0) + 14 * r : cy;

            if (room.corner.isRight)
                x -= width;
            if (!isTopLeft && cy > (y0 + y1) / 2)
                y -= 12 * r;

            if (x >= x0 + 4 * r && x + width <= x1 - 4 * r && y >= y0 && y + 26 * r <= y1)
                ctx.fillText(text, x, y);
        }

        if ('letterSpacing' in ctx)
            ctx.letterSpacing = '0px';
    }

    /* Ops painted in their order, those of a mark whose device does not answer in `muted`,
       the faint ink, each run of either in one call. */
    function paintMarked(drawn, theme, muted) {
        const isMuted = (op) => {
            const key = markOf(op);
            const label = key && labels.get(key);
            return Boolean(label && label.isUnreachable);
        };

        for (const run of runsBy(drawn, isMuted))
            paint(ctx, run.items, view, run.is ? muted : theme);
    }

    /* The plan posed and painted, its labels and its packets over it; false while there is
       nothing to paint. */
    function frame(now) {
        if (!doc)
            return false;

        if (!box) {
            const drawn = pose(doc, {drawing: true}, null, now, {resolve, runnerFor});
            box = planBounds(drawn);
            if (!box)
                return false;
            rooms = findRooms(drawn);
            size();
        }

        const theme = player.theme;
        const isFirst = ops.length === 0;

        fly(now);
        ops = pose(doc, {drawing: true}, null, now, {resolve, runnerFor, place});
        ctx.setTransform(1, 0, 0, 1, 0, 0);
        ctx.clearRect(0, 0, canvas.width, canvas.height);
        const muted = mutedTheme(theme);
        paintMarked(ops, theme, muted);
        drawRings(now);
        drawLabels(ops, now);

        /* the marks again over the labels, so a label's knockout never cuts into one */
        paintMarked(ops.filter((op) => markOf(op)), theme, muted);
        drawPackets(now);

        if (isFirst)
            drawRail();

        if (flight || flights.length > 0 || rings.length > 0 || (!still() && now - namesAt < NAMES_MS))
            request();
        else if (playback.next() !== null)
            wakeForPackets();

        return true;
    }

    /* A frame when the next packet is due. */
    function wakeForPackets() {
        const next = playback.next();

        clearTimeout(playTimer);
        if (next !== null)
            playTimer = setTimeout(() => {
                playTimer = 0;
                request();
            }, Math.max(0, next - performance.now()));
    }

    /* The packets due set off, those under way drawn, each landing given its ring. */
    function drawPackets(now) {
        for (const event of playback.due(now)) {
            if (event.to === null || still())
                rings.push({key: event.to ?? event.from, at: now, isOk: event.isOk});
            else
                flights.push({from: event.from, to: event.to, startAt: now, isOk: event.isOk});
        }

        const theme = player.theme;
        const at = markPlaces(ops);
        const r = ratio;
        ctx.setTransform(1, 0, 0, 1, 0, 0);

        flights = flights.filter((f) => {
            const k = (now - f.startAt) / TRAVEL_MS;
            if (k >= 1 || !at.has(f.from) || !at.has(f.to)) {
                if (at.has(f.to))
                    rings.push({key: f.to, at: now, isOk: f.isOk});
                return false;
            }
            const e = ease(k);
            const [x0, y0] = onScreen(at.get(f.from));
            const [x1, y1] = onScreen(at.get(f.to));
            ctx.beginPath();
            ctx.arc(x0 + (x1 - x0) * e, y0 + (y1 - y0) * e, DOT_PX * r, 0, 2 * Math.PI);
            ctx.fillStyle = f.isOk ? theme.colours[5] : theme.colours[4];
            ctx.fill();
            ctx.lineWidth = (f.isOk ? 0.8 : 1.4) * r;
            ctx.strokeStyle = f.isOk ? theme.colours[0] : theme.colours[8];
            ctx.stroke();
            return true;
        });
    }

    /* The landings' rings, under the labels and the marks, so a label's knockout and a
       mark's face cut them where they cross. */
    function drawRings(now) {
        const theme = player.theme;
        const at = markPlaces(ops);
        const r = ratio;
        ctx.setTransform(1, 0, 0, 1, 0, 0);

        rings = rings.filter((ring) => {
            const k = (now - ring.at) / RING_MS;
            if (k >= 1 || !at.has(ring.key))
                return false;
            const [x, y] = onScreen(at.get(ring.key));
            ctx.beginPath();
            ctx.arc(x, y, MARK_PX * r * (still() ? 1.4 : 1.1 + 0.8 * k), 0, 2 * Math.PI);
            ctx.globalAlpha = 1 - k;
            ctx.lineWidth = 1.5 * r;
            ctx.strokeStyle = ring.isOk ? theme.colours[7] : theme.colours[8];
            ctx.stroke();
            ctx.globalAlpha = 1;
            return true;
        });
    }

    /* What a gesture at the pointer reaches, as the player finds it. */
    function targetAt(event) {
        if (!view || canvas.clientWidth === 0)
            return null;

        const k = canvas.width / canvas.clientWidth;
        return player.targetAt(ctx, ops, view, event.offsetX * k, event.offsetY * k);
    }

    const gesture = player.gesture;

    canvas.addEventListener('pointermove', (event) => {
        const target = targetAt(event);

        if ((target && target.key) !== (hovered && hovered.key)) {
            gesture(hovered, 'leave');
            gesture(target, 'enter');
            hovered = target;
        }

        canvas.style.cursor = labelAt(event) || player.isPressable(target) || pictureAt(event) ? 'pointer' :
            markAt(event) ? 'grab' : '';
    });

    canvas.addEventListener('pointerleave', () => {
        gesture(hovered, 'leave');
        hovered = null;
        canvas.style.cursor = '';
    });

    /* The plan's point under a point of the window, (x, y), where the canvas is what is
       there, nothing over it; null elsewhere, or while nothing is drawn. */
    function dropPoint(x, y) {
        if (!camera || document.elementFromPoint(x, y) !== canvas)
            return null;

        const b = canvas.getBoundingClientRect();
        return planPointAt(camera, x - b.left, y - b.top, width, height);
    }

    /* The canvas's point of a pointer event in the plan's frame. */
    function planPoint(event) {
        const k = canvas.width / canvas.clientWidth;
        return [(event.offsetX * k - view[4]) / view[0], (event.offsetY * k - view[5]) / view[3]];
    }

    /* The mark whose label is under the pointer, by its chain; null for none. */
    function labelAt(event) {
        const k = canvas.width / canvas.clientWidth;
        const x = event.offsetX * k;
        const y = event.offsetY * k;

        for (const [key, b] of labelBoxes) {
            if (x >= b[0] && x <= b[2] && y >= b[1] && y <= b[3])
                return key;
        }

        return null;
    }

    /* The mark under the pointer, any, by its chain; null for none. */
    function anyMarkAt(event) {
        if (!view || canvas.clientWidth === 0)
            return null;

        const k = canvas.width / canvas.clientWidth;
        const hit = hitTest(ctx, ops, view, event.offsetX * k, event.offsetY * k, player.theme);
        return hit ? markOf(hit) : null;
    }

    /* The device's picture under the pointer, by its chain, as its instance in the plan's
       file; null for none. */
    function pictureAt(event) {
        if (!view || canvas.clientWidth === 0)
            return null;

        const k = canvas.width / canvas.clientWidth;
        const hit = hitTest(ctx, ops, view, event.offsetX * k, event.offsetY * k, player.theme);
        const key = hit && hit.instance.length > 0 ? String(hit.instance[0]) : null;
        return key && pictures.has(key) ? key : null;
    }

    function choose(key) {
        if (key === selected)
            return;
        selected = key;
        request();
        if (onSelect)
            onSelect(key);
    }

    /* The draggable mark under the pointer, by its chain; null for none. */
    function markAt(event) {
        if (!view || canvas.clientWidth === 0)
            return null;

        const k = canvas.width / canvas.clientWidth;
        const hit = hitTest(ctx, ops, view, event.offsetX * k, event.offsetY * k, player.theme);
        const key = hit && markOf(hit);
        return key && draggable.has(key) ? key : null;
    }

    /* The two pointers down: how far apart, and the point between them. */
    function pinchOf() {
        const [p, q] = [...pointers.values()];
        return {distance: Math.max(1, Math.hypot(q[0] - p[0], q[1] - p[1])), middle: [(p[0] + q[0]) / 2, (p[1] + q[1]) / 2]};
    }

    /* a mark dragged put back where it was */
    function dropDrag() {
        if (drag && drag.isMoving) {
            if (drag.before)
                places.set(drag.key, drag.before);
            else
                places.delete(drag.key);
            request();
        }
        drag = null;
    }

    /* A press: on a mark the page names draggable, its drag; elsewhere the plan's pan; a
       second pointer, a pinch, what the first began let go. */
    canvas.addEventListener('pointerdown', (event) => {
        if (event.button !== 0)
            return;

        land();
        pointers.set(event.pointerId, [event.offsetX, event.offsetY]);
        if (canvas.setPointerCapture)
            canvas.setPointerCapture(event.pointerId);

        if (pointers.size === 2) {
            dropDrag();
            gesture(pressed, 'release');
            pressed = null;
            pan = null;
            pointerPinch = Object.assign(pinchOf(), {camera});
            isPinchEnding = true;
            return;
        }

        if (pointers.size > 2)
            return;

        const key = markAt(event);
        drag = key ? {key, x: event.offsetX, y: event.offsetY, isMoving: false, before: places.get(key)} : null;
        pan = key || !camera ? null : {x: event.offsetX, y: event.offsetY, camera, isMoving: false};
        pressed = targetAt(event);
        gesture(pressed, 'press');
    });

    canvas.addEventListener('pointermove', (event) => {
        if (!pointers.has(event.pointerId))
            return;

        /* a mouse let go where no release reached the canvas, as under a context menu */
        if (event.pointerType === 'mouse' && event.buttons === 0) {
            endGesture(event);
            return;
        }

        pointers.set(event.pointerId, [event.offsetX, event.offsetY]);

        if (pointerPinch) {
            if (pointers.size < 2)
                return;
            const now = pinchOf();
            const moved = panBy(pointerPinch.camera, now.middle[0] - pointerPinch.middle[0], now.middle[1] - pointerPinch.middle[1]);
            moveTo(zoomAt(moved, now.distance / pointerPinch.distance, now.middle[0], now.middle[1], width, height), false);
            return;
        }

        const from = drag || pan;
        if (!from || (!from.isMoving && Math.hypot(event.offsetX - from.x, event.offsetY - from.y) < DRAG_PX))
            return;

        from.isMoving = true;
        canvas.style.cursor = 'grabbing';

        if (drag) {
            drag.at = planPoint(event);
            places.set(drag.key, drag.at);
            request();
        } else {
            moveTo(panBy(pan.camera, event.offsetX - pan.x, event.offsetY - pan.y), false);
        }
    });

    /* A click: a label chooses its mark, a press and release on one instance is its click,
       anything else chooses the mark under it, or none. */
    function pick(event) {
        const target = targetAt(event);
        const named = labelAt(event);

        if (named)
            choose(named);
        else if (pressed && target && pressed.key === target.key)
            gesture(target, 'click');
        else
            choose(anyMarkAt(event) || pictureAt(event));
    }

    canvas.addEventListener('pointerup', (event) => {
        if (!pointers.has(event.pointerId))
            return;

        pointers.delete(event.pointerId);

        if (isPinchEnding) {
            pointerPinch = null;
            isPinchEnding = pointers.size > 0;
            return;
        }

        const moved = drag && drag.isMoving ? drag : null;
        gesture(pressed, 'release');

        if (moved)
            onPlace && onPlace(moved.key, places.get(moved.key));
        else if (!pan || !pan.isMoving)
            pick(event);

        pressed = null;
        drag = null;
        pan = null;
        canvas.style.cursor = '';
    });

    /* A gesture ended with no release of its own: a mark dragged put back where it was. */
    function endGesture(event) {
        pointers.delete(event.pointerId);
        gesture(pressed, 'release');
        dropDrag();
        pressed = null;
        pan = null;
        pointerPinch = null;
        isPinchEnding = pointers.size > 0;
        canvas.style.cursor = '';
    }

    canvas.addEventListener('pointercancel', endGesture);

    /* A wheel: a pinch or a mouse's wheel zooms about the pointer, two fingers on a trackpad
       move the plan; never the page. */
    canvas.addEventListener('wheel', (event) => {
        event.preventDefault();
        if (!camera)
            return;

        const kind = wheelKind(event, lastWheel);
        lastWheel = {kind, at: event.timeStamp};

        /* Safari tells its pinch as a gesture of its own */
        if (kind === 'pinch' && gesturePinch)
            return;

        const {dx, dy} = wheelPixels(event, height);
        if (kind === 'pan')
            moveTo(panBy(camera, -dx, -dy), false);
        else
            moveTo(zoomAt(camera, zoomFactor(kind, dy), event.offsetX, event.offsetY, width, height), false);
    }, {passive: false});

    /* Safari's pinch on a trackpad, its scale since it began; on a touch screen the pointers
       pinch, and these are let be */
    canvas.addEventListener('gesturestart', (event) => {
        event.preventDefault();
        const b = canvas.getBoundingClientRect();
        gesturePinch = camera ? {camera, x: event.clientX - b.left, y: event.clientY - b.top} : null;
    });

    canvas.addEventListener('gesturechange', (event) => {
        event.preventDefault();
        if (gesturePinch && pointers.size < 2)
            moveTo(zoomAt(gesturePinch.camera, event.scale, gesturePinch.x, gesturePinch.y, width, height), false);
    });

    canvas.addEventListener('gestureend', (event) => {
        event.preventDefault();
        gesturePinch = null;
    });

    /* a double click on the plan's ground goes closer there */
    canvas.addEventListener('dblclick', (event) => {
        if (camera && !labelAt(event) && !anyMarkAt(event) && !pictureAt(event) && !player.isPressable(targetAt(event)))
            moveTo(zoomAt(camera, 2, event.offsetX, event.offsetY, width, height), true);
    });

    canvas.addEventListener('keydown', (event) => {
        if (!camera || event.altKey || event.ctrlKey || event.metaKey)
            return;

        const step = PAN_STEP * Math.min(width, height);
        const moves = {ArrowLeft: [step, 0], ArrowRight: [-step, 0], ArrowUp: [0, step], ArrowDown: [0, -step]};

        if (moves[event.key])
            moveTo(panBy(aim(), moves[event.key][0], moves[event.key][1]), true);
        else if (event.key === '+' || event.key === '=')
            zoomBy(ZOOM_STEP);
        else if (event.key === '-')
            zoomBy(1 / ZOOM_STEP);
        else if (event.key === '0')
            fitAll();
        else
            return;

        event.preventDefault();
    });

    if (typeof ResizeObserver === 'function')
        new ResizeObserver(() => {
            if (frameBox.clientWidth !== width) {
                size();
                request();
            }
        }).observe(frameBox);

    /* Escape lets the chosen go wherever the focus is, a press on the canvas leaving it on the page */
    document.addEventListener('keydown', (event) => {
        if (event.key === 'Escape' && shown && selected !== null && !event.defaultPrevented)
            choose(null);
    });

    /* a window made taller or shorter, zoomed or moved to a display of another ratio, sizes
       the canvas again; a ratio's change is not always told by a resize */
    const refit = () => {
        if (shown) {
            size();
            request();
        }
    };

    window.addEventListener('resize', refit);

    function watchRatio() {
        if (!window.matchMedia)
            return;
        window.matchMedia(`(resolution: ${window.devicePixelRatio || 1}dppx)`).addEventListener('change', () => {
            refit();
            watchRatio();
        }, {once: true});
    }

    watchRatio();

    return {
        /* A plan's document, and how another file it names is found. */
        load(planDoc, resolveFile) {
            doc = planDoc;
            resolve = resolveFile;
            marks = new Map();
            shapes = new Map();
            player.clear();
            box = null;
            ops = [];
            rooms = [];
            request();
        },

        /* The plan with marks added or taken away, its file and every file it names the
           same: drawn on, the instances' state kept, the camera where it is. */
        extend(planDoc) {
            doc = planDoc;
            request();
            railSoon();
        },

        /* The plans to choose among, [{file, title}], and the one shown: a choice above the
           rooms when there are two or more. */
        setPlans(plans, shownFile) {
            planPicker.replaceChildren(...plans.map((p) => h('option', {value: p.file}, p.title)));
            planPicker.value = shownFile;
            planLabel.hidden = plans.length < 2;
        },

        /* The devices not on the plan, [{key, name}], as rows above the rooms'. */
        setUnplaced(rows) {
            rail.drawUnplaced(rows);
        },

        /* Words for a screen reader, as a device placed. */
        announce(text) {
            rail.announce(text);
        },

        /* An instance's inputs by name: those that changed are given to it. */
        setInputs(key, inputs) {
            player.setInputs(key, inputs);
        },

        /* Where marks are in place of their files' points, by chain: [x, y] in the plan's
           frame; a mark being dragged keeps where the pointer is. */
        setPlaces(next) {
            places = new Map(next);
            if (drag && drag.isMoving)
                places.set(drag.key, drag.at);
            request();
            railSoon();
        },

        /* The chains of the marks a drag moves. */
        setDraggable(next) {
            draggable = new Set(next);
        },

        /* The chains of the plan's own pictures of a device, a garage's door or a washing
           machine drawn as itself: a press on one chooses it as a press on a mark does. */
        setPictures(next) {
            pictures = new Set(next);
        },

        /* An APS event between marks, by their chains: {at, from, to, isOk}, to null for one
           of the source's mark alone; played in the order of at, a moment late. */
        play(event) {
            /* out of sight nothing is drawn: none is kept to play all at once later */
            if (!player.isInSight || !shown)
                return;
            playback.add(event, performance.now());
            wakeForPackets();
        },

        /* The gateway's clock may have started anew: the events waiting dropped. */
        replay() {
            playback.reset();
        },

        /* The names shown or hidden, eased. */
        setNames,

        /* The mark chosen by the page, by chain, or none. */
        select(key) {
            selected = key;
            request();
        },

        /* The focus to the plan, once a panel closed; the page left where it is. */
        focusPlan() {
            canvas.focus({preventScroll: true});
        },

        /* Where the page puts the chosen device's panel, slid in over the plan's edge while
           asked, the plan left where it is. */
        panel,

        showPanel(isShown) {
            side.inert = !isShown;
            setClass(figure, 'has-panel', isShown);
        },

        /* Each mark's name and state, by its chain: {name, state, attention, isLit,
           isUnreachable}, isLit its dot amber in the rooms' list, isUnreachable the mark
           and its name drawn in the faint ink. */
        setLabels(next) {
            labels = next;
            request();
            railSoon();
        },

        /* The rows said beside the canvas: {key, text, action, label, onAction, onChoose}, each
           row's text a button that chooses its mark, so the panel is a key's reach too. */
        describe(rows) {
            keyed(says, rows, () => {
                const text = h('button', {type: 'button', class: 'net-link'});
                const button = h('button', {type: 'button', class: 'button'});
                text.addEventListener('click', () => text.onChoose && text.onChoose());
                button.addEventListener('click', () => button.onAction && button.onAction());
                return h('li', {}, text, ' ', button);
            }, (li, row) => {
                const [text, button] = [li.firstChild, li.lastChild];
                setText(text, row.text);
                text.onChoose = row.onChoose;
                button.hidden = !row.action;
                setText(button, row.action || '');
                button.setAttribute('aria-label', row.label || row.action || '');
                button.onAction = row.onAction;
            });
        },

        say(text) {
            setText(note, text);
            note.hidden = !text;
        },

        /* Whether the plan's files are being read: the line shown once it has taken
           LOADING_MS, gone when done. */
        setLoading(isLoading) {
            clearTimeout(loadingTimer);
            loadingTimer = 0;
            frameBox.setAttribute('aria-busy', String(isLoading));

            if (!isLoading)
                loadingLine.hidden = true;
            else if (loadingLine.hidden)
                loadingTimer = setTimeout(() => {
                    loadingTimer = 0;
                    loadingLine.hidden = false;
                }, LOADING_MS);
        },

        show() {
            shown = true;
            player.show();
            size();
            railNow();
            request();
        },

        hide() {
            shown = false;
            player.hide();
            clearTimeout(playTimer);
            playTimer = 0;
            /* out of sight, a flight is where it was going */
            if (flight)
                camera = flight.to;
            flight = null;
            playback.reset();
            flights = [];
            rings = [];
        },
    };
}
