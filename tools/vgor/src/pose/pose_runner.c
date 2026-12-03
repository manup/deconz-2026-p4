/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "dc_mem.h"
#include "pl.h"
#include "pose_inner.h"

#define POSE_EASE_STEPS 24      /* bisections of a cubic easing's x */

/* CSS's cubic-bezier(x1, y1, x2, y2) at x = f, by bisection on x. */
static double poseBezier(double t, double a, double b)
{
    return 3.0 * a * t * (1.0 - t) * (1.0 - t) + 3.0 * b * t * t * (1.0 - t) + t * t * t;
}

static double poseCubicEase(double f, double x1, double y1, double x2, double y2)
{
    double low = 0.0;
    double high = 1.0;
    double middle;
    uint32_t i;

    for (i = 0; i < POSE_EASE_STEPS; i++)
    {
        middle = (low + high) / 2.0;

        if (poseBezier(middle, x1, x2) < f)
            low = middle;
        else
            high = middle;
    }

    return poseBezier((low + high) / 2.0, y1, y2);
}

int PoseTrack_Value(const GrphKey *keys, uint32_t count, double at, int stepped, double *value)
{
    const GrphKey *k0;
    const GrphKey *k1;
    double f;
    uint32_t i;

    if (count == 0)
        return 0;

    *value = keys[0].value;

    if (at <= keys[0].time)
        return 1;

    for (i = 0; i + 1 < count; i++)
    {
        k0 = &keys[i];
        k1 = &keys[i + 1];

        if (at >= k1->time)
            continue;

        *value = k0->value;

        if (stepped || k0->easing == GRPH_EASING_STEP || k1->time == k0->time)
            return 1;

        f = (at - k0->time) / ((double)k1->time - (double)k0->time);

        if (k0->easing == GRPH_EASING_CUBIC)
            f = poseCubicEase(f, k0->e1 / 1000.0, k0->e2 / 1000.0, k0->e3 / 1000.0, k0->e4 / 1000.0);

        *value = PoseMath_Round(k0->value + ((double)k1->value - (double)k0->value) * f);
        return 1;
    }

    *value = keys[count - 1].value;
    return 1;
}

static double poseFraction(const GrphInput *input, double value)
{
    if (input->max == input->min)
        return 0.0;

    return PoseMath_Min(1.0, PoseMath_Max(0.0, (value - input->min) / ((double)input->max - (double)input->min)));
}

static int poseHolds(const GrphTransition *transition, double value)
{
    switch (transition->test)
    {
    case GRPH_TEST_EQUAL:
        return value == transition->a;
    case GRPH_TEST_UNEQUAL:
        return value != transition->a;
    case GRPH_TEST_BELOW:
        return value < transition->a;
    case GRPH_TEST_ABOVE:
        return value > transition->a;
    case GRPH_TEST_WITHIN:
        return value >= transition->a && value <= transition->b;
    case GRPH_TEST_ANY:
        return 1;
    default:
        return 0;
    }
}

static PoseValue *poseInputValue(const PoseRunner *runner, uint32_t id)
{
    uint32_t i;

    for (i = 0; i < runner->valueCount; i++)
    {
        if (runner->values[i].id == id)
            return &runner->values[i].value;
    }

    return 0;
}

/* The input of id, the last of it as a map keeps it. */
static const GrphInput *poseInputById(const PoseRunner *runner, uint32_t id)
{
    const GrphInput *found = 0;
    uint32_t i;

    for (i = 0; i < runner->inputCount; i++)
    {
        if (runner->inputs[i].id == id)
            found = &runner->inputs[i];
    }

    return found;
}

/* The symbol's timeline of id, the last of it. */
static const GrphTimeline *poseTimeline(const PoseRunner *runner, uint32_t id)
{
    const GrphTimeline *timelines = runner->doc->chunks[GRPH_TIME].records;
    const GrphTimeline *found = 0;
    uint32_t i;

    for (i = 0; i < runner->doc->chunks[GRPH_TIME].count; i++)
    {
        if (timelines[i].symbol == runner->symbol->id && timelines[i].id == id)
            found = &timelines[i];
    }

    return found;
}

/* A machine's first state of id, 0 for none. */
static const GrphState *poseState(const PoseRunner *runner, const GrphMachine *machine, uint32_t id)
{
    const void *records;
    const GrphState *states;
    uint32_t count = PoseIndex_Run(runner->doc, GRPH_STAT, machine->first, machine->count, &records);
    uint32_t i;

    states = records;

    for (i = 0; i < count; i++)
    {
        if (states[i].id == id)
            return &states[i];
    }

    return 0;
}

/* The input's value as it moves things: a number's, 0 for none or NaN, a colour's NaN. */
static double poseMoving(const PoseRunner *runner, uint32_t id)
{
    const PoseValue *value = poseInputValue(runner, id);

    if (!value || value->kind == POSE_VALUE_NONE)
        return 0.0;

    if (value->kind != POSE_VALUE_NUMBER)
        return PoseMath_NaN();

    if (value->a != value->a)
        return 0.0;

    return value->a;
}

static double poseRate(const PoseRunner *runner, const GrphState *state)
{
    const GrphInput *input = poseInputById(runner, state->input);
    double speed = 1.0;

    if (state->speed != 0)
        speed = state->speed / 1000.0;

    if (!input)
        return speed;

    return poseFraction(input, poseMoving(runner, input->id)) * speed;
}

static void poseEnter(PoseMachineRun *machine, const GrphState *state, double at)
{
    machine->state = state;
    machine->since = at;
    machine->phase = 0.0;
}

static void poseSetValue(PoseRunner *runner, uint32_t id, PoseValue value)
{
    PoseValue *held = poseInputValue(runner, id);

    if (held)
    {
        *held = value;
        return;
    }

    runner->values[runner->valueCount].id = id;
    runner->values[runner->valueCount].value = value;
    runner->valueCount++;
}

DcStatus PoseRunner_Init(PoseRunner *runner, const GrphDoc *doc, const GrphSymbol *symbol, double now, Arena *arena)
{
    const GrphMachine *machines = doc->chunks[GRPH_STMC].records;
    const void *records;
    PoseValue value;
    uint32_t count = 0;
    uint32_t i;

    Dc_memset(runner, 0, sizeof(*runner));
    runner->doc = doc;
    runner->symbol = symbol;
    runner->last = now;
    runner->inputCount = PoseIndex_Run(doc, GRPH_INPT, symbol->first, symbol->count, &records);
    runner->inputs = records;

    for (i = 0; i < doc->chunks[GRPH_STMC].count; i++)
    {
        if (machines[i].symbol == symbol->id)
            count++;
    }

    runner->values = Arena_Alloc(arena, (runner->inputCount + 1u) * (uint32_t)sizeof(PoseInputValue), sizeof(double));
    runner->machines = Arena_Alloc(arena, (count + 1u) * (uint32_t)sizeof(PoseMachineRun), sizeof(double));

    if (!runner->values || !runner->machines)
        return DC_ERR_NO_SPACE;

    for (i = 0; i < runner->inputCount; i++)
    {
        value = PoseValue_Of(runner->inputs[i].initial);

        if (runner->inputs[i].kind == GRPH_INPUT_COLOUR)
            value.kind = POSE_VALUE_NONE;

        poseSetValue(runner, runner->inputs[i].id, value);
    }

    for (i = 0; i < doc->chunks[GRPH_STMC].count; i++)
    {
        if (machines[i].symbol != symbol->id)
            continue;

        runner->machines[runner->machineCount].machine = &machines[i];
        poseEnter(&runner->machines[runner->machineCount], poseState(runner, &machines[i], machines[i].initial), now);
        runner->machineCount++;
    }

    return DC_OK;
}

int PoseRunner_SetInput(PoseRunner *runner, DcStr name, PoseValue value, double at)
{
    const GrphInput *input = 0;
    const GrphTransition *transitions;
    const GrphTransition *taken;
    const PoseMachineRun *machine;
    const void *records;
    double number;
    uint32_t count;
    uint32_t m;
    uint32_t t;

    for (t = 0; t < runner->inputCount && !input; t++)
    {
        if (DcStr_Equal(runner->doc->texts[runner->inputs[t].name], name))
            input = &runner->inputs[t];
    }

    if (!input)
        return 0;

    poseSetValue(runner, input->id, value);

    if (input->kind == GRPH_INPUT_COLOUR)
        return 1;

    number = PoseValue_Number(value);

    for (m = 0; m < runner->machineCount; m++)
    {
        machine = &runner->machines[m];
        count = PoseIndex_Run(runner->doc, GRPH_TRAN, machine->machine->firstTransition,
                              machine->machine->transitionCount, &records);
        transitions = records;
        taken = 0;

        for (t = 0; t < count && !taken; t++)
        {
            if (transitions[t].input == input->id &&
                (transitions[t].from == 0 || (machine->state && transitions[t].from == machine->state->id)) &&
                poseHolds(&transitions[t], number))
                taken = &transitions[t];
        }

        if (taken)
            poseEnter(&runner->machines[m], poseState(runner, machine->machine, taken->to), at);
    }

    return 1;
}

void PoseRunner_Tick(PoseRunner *runner, double at)
{
    const GrphTimeline *timeline;
    const GrphState *state;
    PoseMachineRun *machine;
    double dt = PoseMath_Max(0.0, at - runner->last);
    double length;
    uint32_t m;

    runner->last = at;

    for (m = 0; m < runner->machineCount; m++)
    {
        machine = &runner->machines[m];
        state = machine->state;

        if (!state)
            continue;

        timeline = poseTimeline(runner, state->timeline);

        if (state->mode == GRPH_MODE_LOOP)
            machine->phase += dt * poseRate(runner, state);

        if (state->mode == GRPH_MODE_ONCE && state->next != 0 && (!timeline || at - machine->since >= timeline->length))
        {
            length = 0.0;

            if (timeline)
                length = timeline->length;

            poseEnter(machine, poseState(runner, machine->machine, state->next), machine->since + length);
        }
    }
}

int PoseRunner_Input(const PoseRunner *runner, uint32_t id, PoseValue *value)
{
    const PoseValue *held = poseInputValue(runner, id);

    if (!held)
        return 0;

    *value = *held;
    return 1;
}

static void poseSet(PoseValues *values, uint32_t object, uint16_t property, PoseValue value)
{
    uint32_t i;

    for (i = 0; i < values->count; i++)
    {
        if (values->sets[i].object == object && values->sets[i].property == property)
        {
            values->sets[i].value = value;
            return;
        }
    }

    values->sets[values->count].object = object;
    values->sets[values->count].property = property;
    values->sets[values->count].value = value;
    values->count++;
}

/* The drives of the symbol's inputs, whatever object they set. */
static int poseDrives(const PoseRunner *runner, const GrphDrive *drive)
{
    return poseInputById(runner, drive->input) != 0;
}

/* Where a state's timeline is at at: by its input for a scrub, its phase for a loop, the
   time since it was entered for any other. */
static double posePlace(const PoseRunner *runner, const PoseMachineRun *machine, double length, double at)
{
    const GrphInput *input;

    switch (machine->state->mode)
    {
    case GRPH_MODE_SCRUB:
        input = poseInputById(runner, machine->state->input);

        if (!input)
            return 0.0;

        return poseFraction(input, poseMoving(runner, input->id)) * length;
    case GRPH_MODE_LOOP:
        if (length > 0.0)
            return Pl_Fmod(machine->phase, length);

        return 0.0;
    default:
        return PoseMath_Min(length, at - machine->since);
    }
}

DcStatus PoseRunner_Values(const PoseRunner *runner, double at, Arena *arena, PoseValues *values)
{
    const GrphDrive *drives = runner->doc->chunks[GRPH_DRIV].records;
    const GrphTimeline *timeline;
    const GrphTrack *tracks;
    const GrphProperty *property;
    const PoseValue *input;
    const void *records;
    uint32_t room = 1;
    uint32_t trackCount;
    uint32_t keyCount;
    uint32_t m;
    uint32_t i;
    double place;
    double value;
    int stepped;

    values->count = 0;

    for (i = 0; i < runner->doc->chunks[GRPH_DRIV].count; i++)
        room += (uint32_t)poseDrives(runner, &drives[i]);

    for (m = 0; m < runner->machineCount; m++)
    {
        if (!runner->machines[m].state)
            continue;

        timeline = poseTimeline(runner, runner->machines[m].state->timeline);

        if (timeline)
            room += PoseIndex_Run(runner->doc, GRPH_TRAK, timeline->first, timeline->count, &records);
    }

    values->sets = Arena_Alloc(arena, room * (uint32_t)sizeof(PoseSet), sizeof(double));

    if (!values->sets)
        return DC_ERR_NO_SPACE;

    for (i = 0; i < runner->doc->chunks[GRPH_DRIV].count; i++)
    {
        input = 0;

        if (poseDrives(runner, &drives[i]))
            input = poseInputValue(runner, drives[i].input);

        if (input && input->kind != POSE_VALUE_NONE)
            poseSet(values, drives[i].object, drives[i].property, *input);
    }

    for (m = 0; m < runner->machineCount; m++)
    {
        if (!runner->machines[m].state)
            continue;

        timeline = poseTimeline(runner, runner->machines[m].state->timeline);

        if (!timeline)
            continue;

        place = posePlace(runner, &runner->machines[m], timeline->length, at);
        trackCount = PoseIndex_Run(runner->doc, GRPH_TRAK, timeline->first, timeline->count, &records);
        tracks = records;

        for (i = 0; i < trackCount; i++)
        {
            property = Grph_PropertyByCode(tracks[i].property);
            stepped = property && (property->unit == GRPH_UNIT_ID || property->unit == GRPH_UNIT_INDEX ||
                                   property->unit == GRPH_UNIT_FLAG);
            keyCount = PoseIndex_Run(runner->doc, GRPH_KEYS, tracks[i].first, tracks[i].count, &records);

            if (PoseTrack_Value(records, keyCount, place, stepped, &value))
                poseSet(values, tracks[i].object, tracks[i].property, PoseValue_Of(value));
        }
    }

    return DC_OK;
}
