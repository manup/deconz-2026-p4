/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "js_run.h"
#include "dc_mem.h"
#include "js_lex.h"
#include "js_native.h"
#include "pl.h"

#define JS_ARGUMENTS_MAX 16

/* 8.9's completion: normal or break, and a value or none ("empty"). */
typedef struct JsCompletion
{
    int isBreak;
    int hasValue;
    JsValue value;
} JsCompletion;

/* What an assignment writes to (8.7): a variable, or a property of a base. */
typedef struct JsReference
{
    int isVariable;
    const char *name;
    uint32_t length;
    JsValue base;
    JsValue key;
} JsReference;

static DcStatus jsEval(JsRun *run, const JsNode *node, JsValue *out);
static DcStatus jsExec(JsRun *run, const JsNode *node, JsCompletion *out);

static DcStatus jsStep(JsRun *run)
{
    run->steps++;

    if (run->steps > JS_STEPS_MAX)
        return JsRun_Raise(run, JS_ERROR_LIMIT, "the run took too many steps");

    return DC_OK;
}

static DcStatus jsDeclare(JsRun *run, const char *name, uint32_t length)
{
    JsValue undefined = Js_Undefined();

    if (Js_Property(run->globals, name, length))
        return DC_OK;

    if (Js_SetProperty(run->arena, run->globals, name, length, &undefined) != DC_OK)
        return JsRun_NoSpace(run);

    return DC_OK;
}

/* 10.5's declaration binding: every var, let and const anywhere is a global undefined from the start. */
static DcStatus jsHoist(JsRun *run, const JsNode *node, uint32_t depth)
{
    const JsNode *child;
    DcStatus status = DC_OK;

    if (!node || depth > 2 * JS_DEPTH_MAX)
        return DC_OK;

    if (node->kind == JS_NODE_DECLARATION)
        return jsDeclare(run, node->text, node->length);

    if (node->kind != JS_NODE_PROGRAM && node->kind != JS_NODE_VAR && node->kind != JS_NODE_IF &&
        node->kind != JS_NODE_FOR && node->kind != JS_NODE_WHILE && node->kind != JS_NODE_BLOCK &&
        node->kind != JS_NODE_SWITCH && node->kind != JS_NODE_CASE)
        return DC_OK;

    for (child = node->first; child && status == DC_OK; child = child->next)
        status = jsHoist(run, child, depth + 1);

    if (status == DC_OK && node->kind != JS_NODE_SWITCH && node->kind != JS_NODE_CASE)
    {
        status = jsHoist(run, node->a, depth + 1);

        if (status == DC_OK)
            status = jsHoist(run, node->b, depth + 1);

        if (status == DC_OK)
            status = jsHoist(run, node->c, depth + 1);

        if (status == DC_OK)
            status = jsHoist(run, node->d, depth + 1);
    }

    return status;
}

static DcStatus jsLookup(JsRun *run, const char *name, uint32_t length, JsValue *out)
{
    const JsValue *variable = Js_Property(run->globals, name, length);

    if (variable)
    {
        *out = *variable;
        return DC_OK;
    }

    if (JsNative_Global(run, name, length, out) == DC_OK)
        return DC_OK;

    return JsRun_Raise(run, JS_ERROR_REFERENCE, "a name that is not defined");
}

static DcStatus jsReference(JsRun *run, const JsNode *node, JsReference *ref)
{
    DcStatus status;

    Dc_memset(ref, 0, sizeof(*ref));

    if (node->kind == JS_NODE_NAME)
    {
        ref->isVariable = 1;
        ref->name = node->text;
        ref->length = node->length;
        return DC_OK;
    }

    status = jsEval(run, node->a, &ref->base);

    if (status != DC_OK)
        return status;

    if (node->kind == JS_NODE_MEMBER)
    {
        ref->key = Js_StaticString(node->text, node->length);
        return DC_OK;
    }

    return jsEval(run, node->b, &ref->key);
}

static DcStatus jsGetReference(JsRun *run, const JsReference *ref, JsValue *out)
{
    if (ref->isVariable)
        return jsLookup(run, ref->name, ref->length, out);

    return JsNative_Get(run, &ref->base, &ref->key, out);
}

/* 8.7.2: a variable is set, or made a global when it is none, as non-strict code makes one. */
static DcStatus jsPutReference(JsRun *run, const JsReference *ref, const JsValue *value)
{
    if (!ref->isVariable)
        return JsNative_Set(run, &ref->base, &ref->key, value);

    if (Js_SetProperty(run->arena, run->globals, ref->name, ref->length, value) != DC_OK)
        return JsRun_NoSpace(run);

    return DC_OK;
}

/* 9.1 with no hint, for + and the relational operators: an object or array as its string. */
static DcStatus jsPrimitive(JsRun *run, const JsValue *value, JsValue *out)
{
    if (value->type == JS_UNDEFINED || value->type == JS_NULL || value->type == JS_BOOL || value->type == JS_NUMBER ||
        value->type == JS_STRING)
    {
        *out = *value;
        return DC_OK;
    }

    if (value->type == JS_DATE)
    {
        *out = Js_Number(value->number);
        return DC_OK;
    }

    if (Js_ToString(run->arena, value, out) != DC_OK)
        return JsRun_NoSpace(run);

    return DC_OK;
}

static int jsCompareText(const JsValue *a, const JsValue *b)
{
    uint32_t n = a->length;
    int order;

    if (b->length < n)
        n = b->length;

    order = Dc_memcmp(a->text, b->text, n);

    if (order != 0)
        return order;

    return (int)a->length - (int)b->length;
}

/* 11.8.5: 1 for a < b, 0 for not, -1 for undefined (NaN). */
static DcStatus jsLess(JsRun *run, const JsValue *a, const JsValue *b, int *result)
{
    JsValue pa;
    JsValue pb;
    double x;
    double y;

    if (jsPrimitive(run, a, &pa) != DC_OK || jsPrimitive(run, b, &pb) != DC_OK)
        return DC_ERR_NO_SPACE;

    if (pa.type == JS_STRING && pb.type == JS_STRING)
    {
        *result = jsCompareText(&pa, &pb) < 0;
        return DC_OK;
    }

    x = Js_ToNumber(&pa);
    y = Js_ToNumber(&pb);

    if (Js_IsNaN(x) || Js_IsNaN(y))
        *result = -1;
    else
        *result = x < y;

    return DC_OK;
}

static DcStatus jsRelational(JsRun *run, JsPunct op, const JsValue *a, const JsValue *b, JsValue *out)
{
    int result = 0;
    DcStatus status;

    if (op == JS_P_LT || op == JS_P_GE)
        status = jsLess(run, a, b, &result);
    else
        status = jsLess(run, b, a, &result);

    if (status != DC_OK)
        return status;

    if (op == JS_P_LT || op == JS_P_GT)
        *out = Js_Bool(result == 1);
    else
        *out = Js_Bool(result == 0);

    return DC_OK;
}

/* 11.6.1 */
static DcStatus jsAdd(JsRun *run, const JsValue *a, const JsValue *b, JsValue *out)
{
    JsValue pa;
    JsValue pb;
    JsValue sa;
    JsValue sb;

    if (jsPrimitive(run, a, &pa) != DC_OK || jsPrimitive(run, b, &pb) != DC_OK)
        return DC_ERR_NO_SPACE;

    if (pa.type != JS_STRING && pb.type != JS_STRING)
    {
        *out = Js_Number(Js_ToNumber(&pa) + Js_ToNumber(&pb));
        return DC_OK;
    }

    if (Js_ToString(run->arena, &pa, &sa) != DC_OK || Js_ToString(run->arena, &pb, &sb) != DC_OK ||
        Js_Concat(run->arena, &sa, &sb, out) != DC_OK)
        return JsRun_NoSpace(run);

    return DC_OK;
}

/* The binary operators but the logical ones, by their punctuator; JS_P_NONE is `in`. */
static DcStatus jsOperate(JsRun *run, JsPunct op, const JsValue *a, const JsValue *b, JsValue *out)
{
    double x = Js_ToNumber(a);
    double y = Js_ToNumber(b);
    int isEqual = 0;

    switch (op)
    {
    case JS_P_PLUS: case JS_P_PLUS_ASSIGN:
        return jsAdd(run, a, b, out);
    case JS_P_MINUS: case JS_P_MINUS_ASSIGN:
        *out = Js_Number(x - y);
        return DC_OK;
    case JS_P_STAR: case JS_P_STAR_ASSIGN:
        *out = Js_Number(x * y);
        return DC_OK;
    case JS_P_SLASH: case JS_P_SLASH_ASSIGN:
        *out = Js_Number(x / y);
        return DC_OK;
    case JS_P_PERCENT: case JS_P_PERCENT_ASSIGN:
        *out = Js_Number(Pl_Fmod(x, y));
        return DC_OK;
    case JS_P_SHL: case JS_P_SHL_ASSIGN:
        *out = Js_Number((int32_t)((uint32_t)Js_ToInt32(x) << (Js_ToUint32(y) & 31)));
        return DC_OK;
    case JS_P_SHR: case JS_P_SHR_ASSIGN:
        *out = Js_Number(Js_ToInt32(x) >> (Js_ToUint32(y) & 31));
        return DC_OK;
    case JS_P_USHR: case JS_P_USHR_ASSIGN:
        *out = Js_Number(Js_ToUint32(x) >> (Js_ToUint32(y) & 31));
        return DC_OK;
    case JS_P_AND: case JS_P_AND_ASSIGN:
        *out = Js_Number(Js_ToInt32(x) & Js_ToInt32(y));
        return DC_OK;
    case JS_P_OR: case JS_P_OR_ASSIGN:
        *out = Js_Number(Js_ToInt32(x) | Js_ToInt32(y));
        return DC_OK;
    case JS_P_XOR: case JS_P_XOR_ASSIGN:
        *out = Js_Number(Js_ToInt32(x) ^ Js_ToInt32(y));
        return DC_OK;
    case JS_P_SEQ:
        *out = Js_Bool(Js_StrictEquals(a, b));
        return DC_OK;
    case JS_P_SNE:
        *out = Js_Bool(!Js_StrictEquals(a, b));
        return DC_OK;
    case JS_P_EQ: case JS_P_NE:
        if (Js_LooseEquals(run->arena, a, b, &isEqual) != DC_OK)
            return JsRun_NoSpace(run);

        *out = Js_Bool(isEqual == (op == JS_P_EQ));
        return DC_OK;
    case JS_P_LT: case JS_P_GT: case JS_P_LE: case JS_P_GE:
        return jsRelational(run, op, a, b, out);
    default:
        if (JsNative_In(run, a, b, &isEqual) != DC_OK)
            return DC_ERR_INVALID;

        *out = Js_Bool(isEqual);
        return DC_OK;
    }
}

static DcStatus jsArguments(JsRun *run, const JsNode *first, JsValue *args, uint32_t *count)
{
    const JsNode *arg;
    DcStatus status;

    *count = 0;

    for (arg = first; arg; arg = arg->next)
    {
        if (*count == JS_ARGUMENTS_MAX)
            return JsRun_Raise(run, JS_ERROR_LIMIT, "more arguments than a call takes");

        status = jsEval(run, arg, &args[*count]);

        if (status != DC_OK)
            return status;

        *count += 1;
    }

    return DC_OK;
}

static DcStatus jsCall(JsRun *run, const JsNode *node, JsValue *out)
{
    JsValue args[JS_ARGUMENTS_MAX];
    JsValue callee;
    uint32_t count = 0;
    DcStatus status = jsEval(run, node->a, &callee);

    if (status == DC_OK)
        status = jsArguments(run, node->first, args, &count);

    if (status != DC_OK)
        return status;

    if (node->kind == JS_NODE_NEW)
        return JsNative_New(run, &callee, args, count, out);

    return JsNative_Call(run, &callee, args, count, out);
}

static DcStatus jsLiteralArray(JsRun *run, const JsNode *node, JsValue *out)
{
    const JsNode *element;
    JsValue value;
    DcStatus status;

    if (Js_NewObject(run->arena, JS_ARRAY, out) != DC_OK)
        return JsRun_NoSpace(run);

    for (element = node->first; element; element = element->next)
    {
        status = jsEval(run, element, &value);

        if (status != DC_OK)
            return status;

        if (Js_Push(run->arena, out->object, &value) != DC_OK)
            return JsRun_NoSpace(run);
    }

    return DC_OK;
}

static DcStatus jsLiteralObject(JsRun *run, const JsNode *node, JsValue *out)
{
    const JsNode *property;
    JsValue value;
    DcStatus status;

    if (Js_NewObject(run->arena, JS_OBJECT, out) != DC_OK)
        return JsRun_NoSpace(run);

    for (property = node->first; property; property = property->next)
    {
        status = jsEval(run, property->a, &value);

        if (status != DC_OK)
            return status;

        if (Js_SetProperty(run->arena, out->object, property->text, property->length, &value) != DC_OK)
            return JsRun_NoSpace(run);
    }

    return DC_OK;
}

static DcStatus jsEvalUnary(JsRun *run, const JsNode *node, JsValue *out)
{
    JsValue value;
    DcStatus status = jsEval(run, node->a, &value);

    if (status != DC_OK)
        return status;

    switch (node->op)
    {
    case JS_P_NOT:
        *out = Js_Bool(!Js_ToBoolean(&value));
        break;

    case JS_P_TILDE:
        *out = Js_Number(~Js_ToInt32(Js_ToNumber(&value)));
        break;

    case JS_P_MINUS:
        *out = Js_Number(-Js_ToNumber(&value));
        break;

    default:
        *out = Js_Number(Js_ToNumber(&value));
        break;
    }

    return DC_OK;
}

/* 11.3 and 11.4.4/11.4.5: the old value as a number, the new one written, either answered. */
static DcStatus jsUpdate(JsRun *run, const JsNode *node, JsValue *out)
{
    JsReference ref;
    JsValue old;
    JsValue updated;
    double number;
    DcStatus status = jsReference(run, node->a, &ref);

    if (status == DC_OK)
        status = jsGetReference(run, &ref, &old);

    if (status != DC_OK)
        return status;

    number = Js_ToNumber(&old);
    updated = Js_Number(number + 1);

    if (node->op == JS_P_DEC)
        updated = Js_Number(number - 1);

    status = jsPutReference(run, &ref, &updated);

    if (node->isPrefix)
        *out = updated;
    else
        *out = Js_Number(number);

    return status;
}

/* 11.13: = writes the value; a compound one the operator of what is there and the value. */
static DcStatus jsAssign(JsRun *run, const JsNode *node, JsValue *out)
{
    JsReference ref;
    JsValue old;
    JsValue value;
    DcStatus status = jsReference(run, node->a, &ref);

    if (status == DC_OK && node->op != JS_P_ASSIGN)
        status = jsGetReference(run, &ref, &old);

    if (status == DC_OK)
        status = jsEval(run, node->b, &value);

    if (status == DC_OK && node->op != JS_P_ASSIGN)
        status = jsOperate(run, (JsPunct)node->op, &old, &value, &value);

    if (status == DC_OK)
        status = jsPutReference(run, &ref, &value);

    *out = value;
    return status;
}

static DcStatus jsEvalNode(JsRun *run, const JsNode *node, JsValue *out)
{
    JsReference ref;
    JsValue left;
    JsValue right;
    DcStatus status;

    switch (node->kind)
    {
    case JS_NODE_NUMBER:
        *out = Js_Number(node->number);
        return DC_OK;

    case JS_NODE_STRING:
        *out = Js_StaticString(node->text, node->length);
        return DC_OK;

    case JS_NODE_LITERAL:
        if (node->op == JS_KW_NULL)
            *out = Js_Null();
        else
            *out = Js_Bool(node->op == JS_KW_TRUE);

        return DC_OK;

    case JS_NODE_NAME:
        return jsLookup(run, node->text, node->length, out);

    case JS_NODE_ARRAY:
        return jsLiteralArray(run, node, out);

    case JS_NODE_OBJECT:
        return jsLiteralObject(run, node, out);

    case JS_NODE_MEMBER:
    case JS_NODE_INDEX:
        status = jsReference(run, node, &ref);

        if (status != DC_OK)
            return status;

        return jsGetReference(run, &ref, out);

    case JS_NODE_CALL:
    case JS_NODE_NEW:
        return jsCall(run, node, out);

    case JS_NODE_UNARY:
        return jsEvalUnary(run, node, out);

    case JS_NODE_UPDATE:
        return jsUpdate(run, node, out);

    case JS_NODE_ASSIGN:
        return jsAssign(run, node, out);

    case JS_NODE_CONDITIONAL:
        status = jsEval(run, node->a, &left);

        if (status != DC_OK)
            return status;

        if (Js_ToBoolean(&left))
            return jsEval(run, node->b, out);

        return jsEval(run, node->c, out);

    case JS_NODE_LOGICAL:
        status = jsEval(run, node->a, &left);

        if (status != DC_OK)
            return status;

        /* && answers the first when it is false, || when it is true; else the second */
        if (Js_ToBoolean(&left) == (node->op == JS_P_OROR))
        {
            *out = left;
            return DC_OK;
        }

        return jsEval(run, node->b, out);

    case JS_NODE_BINARY:
        status = jsEval(run, node->a, &left);

        if (status == DC_OK)
            status = jsEval(run, node->b, &right);

        if (status != DC_OK)
            return status;

        return jsOperate(run, (JsPunct)node->op, &left, &right, out);

    default:
        return JsRun_Raise(run, JS_ERROR_SYNTAX, "a statement where an expression was expected");
    }
}

static DcStatus jsEval(JsRun *run, const JsNode *node, JsValue *out)
{
    DcStatus status;

    run->depth++;

    if (run->depth > JS_DEPTH_MAX)
        return JsRun_Raise(run, JS_ERROR_LIMIT, "evaluated too deep");

    *out = Js_Undefined();
    status = jsEvalNode(run, node, out);
    run->depth--;
    return status;
}

static void jsNormal(JsCompletion *out)
{
    out->isBreak = 0;
    out->hasValue = 0;
    out->value = Js_Undefined();
}

/* 12.1: the last value any of them had; a break ends them, carrying it. */
static DcStatus jsExecList(JsRun *run, const JsNode *first, JsCompletion *out)
{
    const JsNode *statement;
    JsCompletion one;
    DcStatus status;

    jsNormal(out);

    for (statement = first; statement; statement = statement->next)
    {
        status = jsExec(run, statement, &one);

        if (status != DC_OK)
            return status;

        if (one.hasValue)
        {
            out->hasValue = 1;
            out->value = one.value;
        }

        if (one.isBreak)
        {
            out->isBreak = 1;
            return DC_OK;
        }
    }

    return DC_OK;
}

static DcStatus jsExecVar(JsRun *run, const JsNode *node)
{
    const JsNode *declaration;
    JsReference ref;
    JsValue value;
    DcStatus status;

    for (declaration = node->first; declaration; declaration = declaration->next)
    {
        if (!declaration->a)
            continue;

        status = jsEval(run, declaration->a, &value);

        if (status != DC_OK)
            return status;

        Dc_memset(&ref, 0, sizeof(ref));
        ref.isVariable = 1;
        ref.name = declaration->text;
        ref.length = declaration->length;
        status = jsPutReference(run, &ref, &value);

        if (status != DC_OK)
            return status;
    }

    return DC_OK;
}

/* 12.6: a loop's value is its body's last; a break ends it normally. */
static DcStatus jsLoopBody(JsRun *run, const JsNode *body, JsCompletion *out, int *isDone)
{
    JsCompletion one;
    DcStatus status = jsStep(run);

    *isDone = 0;

    if (status == DC_OK)
        status = jsExec(run, body, &one);

    if (status != DC_OK)
        return status;

    if (one.hasValue)
    {
        out->hasValue = 1;
        out->value = one.value;
    }

    *isDone = one.isBreak;
    return DC_OK;
}

static DcStatus jsTest(JsRun *run, const JsNode *test, int *isTrue)
{
    JsValue value;
    DcStatus status;

    *isTrue = 1;

    if (!test)
        return DC_OK;

    status = jsEval(run, test, &value);

    if (status == DC_OK)
        *isTrue = Js_ToBoolean(&value);

    return status;
}

static DcStatus jsExecLoop(JsRun *run, const JsNode *node, JsCompletion *out)
{
    JsCompletion init;
    JsValue ignored;
    DcStatus status = DC_OK;
    int isTrue = 0;
    int isDone = 0;

    jsNormal(out);

    if (node->kind == JS_NODE_FOR && node->a)
        status = jsExec(run, node->a, &init);

    while (status == DC_OK)
    {
        status = jsTest(run, node->b, &isTrue);

        if (node->kind == JS_NODE_WHILE)
            status = jsTest(run, node->a, &isTrue);

        if (status != DC_OK || !isTrue)
            break;

        status = jsLoopBody(run, node->d, out, &isDone);

        if (status != DC_OK || isDone)
            break;

        if (node->kind == JS_NODE_FOR && node->c)
            status = jsEval(run, node->c, &ignored);
    }

    out->isBreak = 0;
    return status;
}

/* 12.11: the first case whose value is === the discriminant's, in order, else default; from there on to a break. */
static DcStatus jsExecSwitch(JsRun *run, const JsNode *node, JsCompletion *out)
{
    const JsNode *clause;
    const JsNode *start = 0;
    const JsNode *fallback = 0;
    JsCompletion one;
    JsValue discriminant;
    JsValue value;
    DcStatus status = jsEval(run, node->a, &discriminant);

    jsNormal(out);

    for (clause = node->first; clause && status == DC_OK && !start; clause = clause->next)
    {
        if (!clause->a)
        {
            fallback = clause;
            continue;
        }

        status = jsEval(run, clause->a, &value);

        if (status == DC_OK && Js_StrictEquals(&discriminant, &value))
            start = clause;
    }

    if (status != DC_OK)
        return status;

    if (!start)
        start = fallback;

    for (clause = start; clause; clause = clause->next)
    {
        status = jsExecList(run, clause->first, &one);

        if (status != DC_OK)
            return status;

        if (one.hasValue)
        {
            out->hasValue = 1;
            out->value = one.value;
        }

        if (one.isBreak)
            break;
    }

    return DC_OK;
}

/* A thrown value: one of the error kinds as that kind, anything else as thrown, with its text. */
static DcStatus jsThrow(JsRun *run, const JsNode *node)
{
    JsValue value;
    JsValue text;
    DcStatus status = jsEval(run, node->a, &value);

    if (status != DC_OK)
        return status;

    if (value.type == JS_ERROR)
        return JsRun_Raise(run, (JsErrorKind)value.native, value.text);

    if (Js_ToString(run->arena, &value, &text) != DC_OK)
        return JsRun_NoSpace(run);

    return JsRun_Raise(run, JS_ERROR_THROWN, text.text);
}

static DcStatus jsExec(JsRun *run, const JsNode *node, JsCompletion *out)
{
    JsValue test;
    DcStatus status = jsStep(run);

    jsNormal(out);

    if (status != DC_OK)
        return status;

    switch (node->kind)
    {
    case JS_NODE_PROGRAM:
    case JS_NODE_BLOCK:
        return jsExecList(run, node->first, out);

    case JS_NODE_VAR:
        return jsExecVar(run, node);

    case JS_NODE_EXPRESSION:
        out->hasValue = 1;
        return jsEval(run, node->a, &out->value);

    case JS_NODE_IF:
        status = jsEval(run, node->a, &test);

        if (status != DC_OK)
            return status;

        if (Js_ToBoolean(&test))
            return jsExec(run, node->b, out);

        if (node->c)
            return jsExec(run, node->c, out);

        return DC_OK;

    case JS_NODE_FOR:
    case JS_NODE_WHILE:
        return jsExecLoop(run, node, out);

    case JS_NODE_SWITCH:
        return jsExecSwitch(run, node, out);

    case JS_NODE_BREAK:
        out->isBreak = 1;
        return DC_OK;

    case JS_NODE_THROW:
        return jsThrow(run, node);

    default:
        return DC_OK;
    }
}

DcStatus Js_Run(const JsProgram *program, const JsHost *host, Arena *scratch, JsValue *result, JsError *error)
{
    JsCompletion completion;
    JsValue globals;
    JsRun run;
    DcStatus status;

    Dc_memset(&run, 0, sizeof(run));
    Dc_memset(error, 0, sizeof(*error));
    run.host = host;
    run.arena = scratch;
    run.error = error;
    *result = Js_Undefined();

    if (Js_NewObject(scratch, JS_OBJECT, &globals) != DC_OK)
        return JsRun_NoSpace(&run);

    run.globals = globals.object;
    status = jsHoist(&run, program->body, 0);

    if (status == DC_OK)
        status = jsExec(&run, program->body, &completion);

    if (status != DC_OK)
        return status;

    if (completion.hasValue)
        *result = completion.value;

    return DC_OK;
}
