/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "js_parse.h"
#include "dc_mem.h"
#include "js_lex.h"

#define JS_NUMBER_KEY_MAX 32

typedef struct JsParser
{
    JsLexer lexer;
    JsToken token;                  /* the one being looked at */
    Arena *arena;
    JsError *error;
    uint32_t depth;
    int hasFailed;
} JsParser;

/* A list being built, its end kept. */
typedef struct JsList
{
    JsNode *first;
    JsNode *last;
} JsList;

static JsNode *jsExpression(JsParser *p);
static JsNode *jsAssignment(JsParser *p);
static JsNode *jsStatement(JsParser *p);

static JsNode *jsFail(JsParser *p, JsErrorKind kind, const char *why)
{
    if (!p->hasFailed)
    {
        p->hasFailed = 1;
        p->error->kind = kind;
        p->error->message = why;
        p->error->position = p->token.start;
    }

    return 0;
}

static void jsAdvance(JsParser *p)
{
    JsLex_Next(&p->lexer, &p->token);

    if (p->token.type == JS_TOK_ERROR)
        jsFail(p, JS_ERROR_SYNTAX, p->token.error);
}

static int jsIsPunct(const JsParser *p, JsPunct punct)
{
    return p->token.type == JS_TOK_PUNCT && p->token.punct == punct;
}

static int jsIsKeyword(const JsParser *p, JsKeyword keyword)
{
    return p->token.type == JS_TOK_KEYWORD && p->token.keyword == keyword;
}

static int jsExpect(JsParser *p, JsPunct punct, const char *why)
{
    if (!jsIsPunct(p, punct))
    {
        jsFail(p, JS_ERROR_SYNTAX, why);
        return 0;
    }

    jsAdvance(p);
    return !p->hasFailed;
}

/* 7.9.1: a ';', or one inserted before '}', at the end, or after a line terminator. */
static int jsSemicolon(JsParser *p)
{
    if (jsIsPunct(p, JS_P_SEMICOLON))
    {
        jsAdvance(p);
        return !p->hasFailed;
    }

    if (jsIsPunct(p, JS_P_RBRACE) || p->token.type == JS_TOK_END || p->token.isAfterNewline)
        return 1;

    jsFail(p, JS_ERROR_SYNTAX, "a ';' or the end of a line was expected");
    return 0;
}

static JsNode *jsNode(JsParser *p, JsNodeKind kind)
{
    JsNode *node = (JsNode *)Arena_Alloc(p->arena, (uint32_t)sizeof(JsNode), ARENA_ALIGN_MAX);

    if (!node)
        return jsFail(p, JS_ERROR_LIMIT, "no room for the program");

    Dc_memset(node, 0, sizeof(*node));
    node->kind = (uint8_t)kind;
    node->position = p->token.start;
    return node;
}

static void jsAppend(JsList *list, JsNode *node)
{
    if (!list->first)
        list->first = node;
    else
        list->last->next = node;

    list->last = node;
}

static int jsEnter(JsParser *p)
{
    p->depth++;

    if (p->depth > JS_DEPTH_MAX)
    {
        jsFail(p, JS_ERROR_LIMIT, "nested too deep");
        return 0;
    }

    return 1;
}

static void jsLeave(JsParser *p)
{
    p->depth--;
}

/* The token's own text, terminated, into the arena: a name, or a keyword used as a property name. */
static int jsTokenText(JsParser *p, JsNode *node)
{
    char *text = (char *)Arena_Alloc(p->arena, p->token.length + 1, 1);

    if (!text)
    {
        jsFail(p, JS_ERROR_LIMIT, "no room for the program");
        return 0;
    }

    Dc_memcpy(text, p->lexer.source + p->token.start, p->token.length);
    text[p->token.length] = '\0';
    node->text = text;
    node->length = p->token.length;
    return 1;
}

static int jsHex(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';

    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;

    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;

    return -1;
}

/* A code point as UTF-8; how many octets. */
static uint32_t jsUtf8(uint32_t code, char *out)
{
    if (code < 0x80)
    {
        out[0] = (char)code;
        return 1;
    }

    if (code < 0x800)
    {
        out[0] = (char)(0xc0 | (code >> 6));
        out[1] = (char)(0x80 | (code & 0x3f));
        return 2;
    }

    out[0] = (char)(0xe0 | (code >> 12));
    out[1] = (char)(0x80 | ((code >> 6) & 0x3f));
    out[2] = (char)(0x80 | (code & 0x3f));
    return 3;
}

/* n hex digits at s, or -1. */
static int32_t jsHexDigits(const char *s, uint32_t n, uint32_t left)
{
    int32_t value = 0;
    uint32_t i;
    int digit;

    if (left < n)
        return -1;

    for (i = 0; i < n; i++)
    {
        digit = jsHex(s[i]);

        if (digit < 0)
            return -1;

        value = value * 16 + digit;
    }

    return value;
}

/* One escape after the backslash at s (7.8.4); how many source octets it took, 0 for a bad one. */
static uint32_t jsEscape(const char *s, uint32_t left, char *out, uint32_t *written)
{
    int32_t code;

    *written = 1;

    switch (s[0])
    {
    case 'n': out[0] = '\n'; return 1;
    case 't': out[0] = '\t'; return 1;
    case 'r': out[0] = '\r'; return 1;
    case 'b': out[0] = '\b'; return 1;
    case 'f': out[0] = '\f'; return 1;
    case 'v': out[0] = '\v'; return 1;
    case '0': out[0] = '\0'; return 1;

    case '\r':
        *written = 0;

        if (left > 1 && s[1] == '\n')
            return 2;

        return 1;

    case '\n':
        *written = 0;
        return 1;

    case 'x':
        code = jsHexDigits(s + 1, 2, left - 1);

        if (code < 0)
            return 0;

        *written = jsUtf8((uint32_t)code, out);
        return 3;

    case 'u':
        code = jsHexDigits(s + 1, 4, left - 1);

        if (code < 0)
            return 0;

        *written = jsUtf8((uint32_t)code, out);
        return 5;

    default:
        out[0] = s[0];
        return 1;
    }
}

/* The string token's value, its quotes off and its escapes read. */
static int jsStringText(JsParser *p, JsNode *node)
{
    const char *s = p->lexer.source + p->token.start + 1;
    uint32_t length = p->token.length - 2;
    char *text = (char *)Arena_Alloc(p->arena, length * 3 + 1, 1);
    uint32_t at = 0;
    uint32_t i = 0;
    uint32_t taken;
    uint32_t written;

    if (!text)
    {
        jsFail(p, JS_ERROR_LIMIT, "no room for the program");
        return 0;
    }

    while (i < length)
    {
        if (s[i] != '\\')
        {
            text[at] = s[i];
            at++;
            i++;
            continue;
        }

        taken = jsEscape(s + i + 1, length - i - 1, text + at, &written);

        if (taken == 0)
        {
            jsFail(p, JS_ERROR_SYNTAX, "an escape that is none");
            return 0;
        }

        at += written;
        i += 1 + taken;
    }

    text[at] = '\0';
    node->text = text;
    node->length = at;
    return 1;
}

/* An object literal's key: a name, a keyword, a string or a number, as the string 11.1.5 makes of it. */
static int jsPropertyKey(JsParser *p, JsNode *node)
{
    char number[JS_NUMBER_KEY_MAX];
    uint32_t length;
    char *text;

    if (p->token.type == JS_TOK_NAME || p->token.type == JS_TOK_KEYWORD)
        return jsTokenText(p, node);

    if (p->token.type == JS_TOK_STRING)
        return jsStringText(p, node);

    if (p->token.type != JS_TOK_NUMBER)
    {
        jsFail(p, JS_ERROR_SYNTAX, "a property name was expected");
        return 0;
    }

    length = Js_NumberText(p->token.number, number, sizeof(number));
    text = (char *)Arena_Alloc(p->arena, length + 1, 1);

    if (!text)
    {
        jsFail(p, JS_ERROR_LIMIT, "no room for the program");
        return 0;
    }

    Dc_memcpy(text, number, length + 1);
    node->text = text;
    node->length = length;
    return 1;
}

static JsNode *jsObjectLiteral(JsParser *p)
{
    JsNode *object = jsNode(p, JS_NODE_OBJECT);
    JsNode *property;
    JsList list = { 0, 0 };

    jsAdvance(p);

    while (object && !p->hasFailed && !jsIsPunct(p, JS_P_RBRACE))
    {
        property = jsNode(p, JS_NODE_PROPERTY);

        if (!property || !jsPropertyKey(p, property))
            return 0;

        jsAdvance(p);

        if (!jsExpect(p, JS_P_COLON, "a ':' after a property name was expected"))
            return 0;

        property->a = jsAssignment(p);

        if (!property->a)
            return 0;

        jsAppend(&list, property);

        if (!jsIsPunct(p, JS_P_COMMA))
            break;

        jsAdvance(p);
    }

    if (!object || !jsExpect(p, JS_P_RBRACE, "a '}' closing the object was expected"))
        return 0;

    object->first = list.first;
    return object;
}

/* Elements, or arguments: assignment expressions by commas until close. */
static int jsExpressionList(JsParser *p, JsPunct close, JsList *list)
{
    JsNode *element;

    while (!p->hasFailed && !jsIsPunct(p, close))
    {
        element = jsAssignment(p);

        if (!element)
            return 0;

        jsAppend(list, element);

        if (!jsIsPunct(p, JS_P_COMMA))
            break;

        jsAdvance(p);
    }

    return jsExpect(p, close, "a list was not closed");
}

static JsNode *jsPrimary(JsParser *p)
{
    JsNode *node = 0;
    JsList list = { 0, 0 };

    if (p->token.type == JS_TOK_NUMBER)
    {
        node = jsNode(p, JS_NODE_NUMBER);

        if (node)
            node->number = p->token.number;
    }
    else if (p->token.type == JS_TOK_STRING)
    {
        node = jsNode(p, JS_NODE_STRING);

        if (node && !jsStringText(p, node))
            return 0;
    }
    else if (p->token.type == JS_TOK_NAME)
    {
        node = jsNode(p, JS_NODE_NAME);

        if (node && !jsTokenText(p, node))
            return 0;
    }
    else if (jsIsKeyword(p, JS_KW_TRUE) || jsIsKeyword(p, JS_KW_FALSE) || jsIsKeyword(p, JS_KW_NULL))
    {
        node = jsNode(p, JS_NODE_LITERAL);

        if (node)
            node->op = (uint8_t)p->token.keyword;
    }
    else if (jsIsPunct(p, JS_P_LPAREN))
    {
        jsAdvance(p);
        node = jsExpression(p);

        if (!node || !jsExpect(p, JS_P_RPAREN, "a ')' was expected"))
            return 0;

        return node;
    }
    else if (jsIsPunct(p, JS_P_LBRACKET))
    {
        node = jsNode(p, JS_NODE_ARRAY);
        jsAdvance(p);

        if (!node || !jsExpressionList(p, JS_P_RBRACKET, &list))
            return 0;

        node->first = list.first;
        return node;
    }
    else if (jsIsPunct(p, JS_P_LBRACE))
    {
        return jsObjectLiteral(p);
    }
    else if (p->token.type == JS_TOK_KEYWORD && p->token.keyword > JS_KW_UNSUPPORTED)
    {
        return jsFail(p, JS_ERROR_SYNTAX, "a keyword no DDF uses, which this interpreter does not support");
    }
    else
    {
        return jsFail(p, JS_ERROR_SYNTAX, "an expression was expected");
    }

    if (node)
        jsAdvance(p);

    return node;
}

/* The member and call chain after an expression: .name, [index], (arguments). */
static JsNode *jsChain(JsParser *p, JsNode *node, int mayCall)
{
    JsNode *next;
    JsList list;

    while (node && !p->hasFailed)
    {
        if (jsIsPunct(p, JS_P_DOT))
        {
            jsAdvance(p);

            if (p->token.type != JS_TOK_NAME && p->token.type != JS_TOK_KEYWORD)
                return jsFail(p, JS_ERROR_SYNTAX, "a name after '.' was expected");

            next = jsNode(p, JS_NODE_MEMBER);

            if (!next || !jsTokenText(p, next))
                return 0;

            jsAdvance(p);
        }
        else if (jsIsPunct(p, JS_P_LBRACKET))
        {
            next = jsNode(p, JS_NODE_INDEX);
            jsAdvance(p);

            if (!next)
                return 0;

            next->b = jsExpression(p);

            if (!next->b || !jsExpect(p, JS_P_RBRACKET, "a ']' was expected"))
                return 0;
        }
        else if (mayCall && jsIsPunct(p, JS_P_LPAREN))
        {
            next = jsNode(p, JS_NODE_CALL);
            jsAdvance(p);
            list.first = 0;
            list.last = 0;

            if (!next || !jsExpressionList(p, JS_P_RPAREN, &list))
                return 0;

            next->first = list.first;
        }
        else
        {
            break;
        }

        next->a = node;
        node = next;
    }

    return node;
}

/* 11.2.2: new, its constructor's member chain, and its arguments when it has them. */
static JsNode *jsNew(JsParser *p)
{
    JsNode *node = jsNode(p, JS_NODE_NEW);
    JsList list = { 0, 0 };

    jsAdvance(p);

    if (!node || !jsEnter(p))
        return 0;

    if (jsIsKeyword(p, JS_KW_NEW))
        node->a = jsNew(p);
    else
        node->a = jsChain(p, jsPrimary(p), 0);

    jsLeave(p);

    if (!node->a)
        return 0;

    if (jsIsPunct(p, JS_P_LPAREN))
    {
        jsAdvance(p);

        if (!jsExpressionList(p, JS_P_RPAREN, &list))
            return 0;
    }

    node->first = list.first;
    return node;
}

static int jsIsReference(const JsNode *node)
{
    return node->kind == JS_NODE_NAME || node->kind == JS_NODE_MEMBER || node->kind == JS_NODE_INDEX;
}

static JsNode *jsPostfix(JsParser *p)
{
    JsNode *node;
    JsNode *update;

    if (jsIsKeyword(p, JS_KW_NEW))
        node = jsChain(p, jsNew(p), 1);
    else
        node = jsChain(p, jsPrimary(p), 1);

    /* 7.9.1's restricted production: no line terminator before a postfix ++ or -- */
    if (!node || p->token.isAfterNewline || !(jsIsPunct(p, JS_P_INC) || jsIsPunct(p, JS_P_DEC)))
        return node;

    if (!jsIsReference(node))
        return jsFail(p, JS_ERROR_SYNTAX, "++ or -- of what cannot be assigned");

    update = jsNode(p, JS_NODE_UPDATE);

    if (!update)
        return 0;

    update->op = (uint8_t)p->token.punct;
    update->a = node;
    jsAdvance(p);
    return update;
}

static JsNode *jsUnary(JsParser *p)
{
    JsNode *node;
    JsPunct op = p->token.punct;

    if (p->token.type != JS_TOK_PUNCT ||
        !(op == JS_P_NOT || op == JS_P_TILDE || op == JS_P_MINUS || op == JS_P_PLUS || op == JS_P_INC ||
          op == JS_P_DEC))
        return jsPostfix(p);

    node = jsNode(p, JS_NODE_UNARY);

    if (!node || !jsEnter(p))
        return 0;

    jsAdvance(p);
    node->op = (uint8_t)op;
    node->a = jsUnary(p);
    jsLeave(p);

    if (!node->a)
        return 0;

    if (op == JS_P_INC || op == JS_P_DEC)
    {
        if (!jsIsReference(node->a))
            return jsFail(p, JS_ERROR_SYNTAX, "++ or -- of what cannot be assigned");

        node->kind = JS_NODE_UPDATE;
        node->isPrefix = 1;
    }

    return node;
}

/* 11.5 to 11.11's precedences, the loosest 1; 0 for no binary operator. */
static uint32_t jsPrecedence(const JsParser *p)
{
    if (jsIsKeyword(p, JS_KW_IN))
        return 7;

    if (p->token.type != JS_TOK_PUNCT)
        return 0;

    switch (p->token.punct)
    {
    case JS_P_OROR: return 1;
    case JS_P_ANDAND: return 2;
    case JS_P_OR: return 3;
    case JS_P_XOR: return 4;
    case JS_P_AND: return 5;
    case JS_P_EQ: case JS_P_NE: case JS_P_SEQ: case JS_P_SNE: return 6;
    case JS_P_LT: case JS_P_GT: case JS_P_LE: case JS_P_GE: return 7;
    case JS_P_SHL: case JS_P_SHR: case JS_P_USHR: return 8;
    case JS_P_PLUS: case JS_P_MINUS: return 9;
    case JS_P_STAR: case JS_P_SLASH: case JS_P_PERCENT: return 10;
    default: return 0;
    }
}

/* Left-associative operators of at least minimum, by precedence climbing. */
static JsNode *jsBinary(JsParser *p, uint32_t minimum)
{
    JsNode *left;
    JsNode *node;
    uint32_t precedence;

    if (!jsEnter(p))
        return 0;

    left = jsUnary(p);

    while (left && !p->hasFailed)
    {
        precedence = jsPrecedence(p);

        if (precedence == 0 || precedence < minimum)
            break;

        node = jsNode(p, JS_NODE_BINARY);

        if (!node)
            return 0;

        if (jsIsKeyword(p, JS_KW_IN))
            node->op = (uint8_t)JS_P_NONE;
        else
            node->op = (uint8_t)p->token.punct;

        if (p->token.punct == JS_P_ANDAND || p->token.punct == JS_P_OROR)
            node->kind = JS_NODE_LOGICAL;

        jsAdvance(p);
        node->a = left;
        node->b = jsBinary(p, precedence + 1);

        if (!node->b)
            return 0;

        left = node;
    }

    jsLeave(p);
    return left;
}

static JsNode *jsConditional(JsParser *p)
{
    JsNode *test = jsBinary(p, 1);
    JsNode *node;

    if (!test || !jsIsPunct(p, JS_P_QUESTION))
        return test;

    node = jsNode(p, JS_NODE_CONDITIONAL);

    if (!node)
        return 0;

    jsAdvance(p);
    node->a = test;
    node->b = jsAssignment(p);

    if (!node->b || !jsExpect(p, JS_P_COLON, "a ':' of a conditional was expected"))
        return 0;

    node->c = jsAssignment(p);

    if (!node->c)
        return 0;

    return node;
}

static int jsIsAssignment(const JsParser *p)
{
    if (p->token.type != JS_TOK_PUNCT)
        return 0;

    return p->token.punct >= JS_P_ASSIGN && p->token.punct <= JS_P_XOR_ASSIGN;
}

static JsNode *jsAssignment(JsParser *p)
{
    JsNode *target;
    JsNode *node;

    if (!jsEnter(p))
        return 0;

    target = jsConditional(p);

    if (target && jsIsAssignment(p))
    {
        if (!jsIsReference(target))
            return jsFail(p, JS_ERROR_SYNTAX, "an assignment to what cannot be assigned");

        node = jsNode(p, JS_NODE_ASSIGN);

        if (!node)
            return 0;

        node->op = (uint8_t)p->token.punct;
        jsAdvance(p);
        node->a = target;
        node->b = jsAssignment(p);

        if (!node->b)
            return 0;

        target = node;
    }

    jsLeave(p);
    return target;
}

/* No DDF uses the comma operator: an expression is one assignment expression. */
static JsNode *jsExpression(JsParser *p)
{
    return jsAssignment(p);
}

/* var, let, const: declarations by commas, without the semicolon. */
static JsNode *jsVar(JsParser *p)
{
    JsNode *node = jsNode(p, JS_NODE_VAR);
    JsNode *declaration;
    JsList list = { 0, 0 };

    jsAdvance(p);

    while (node && !p->hasFailed)
    {
        if (p->token.type != JS_TOK_NAME)
            return jsFail(p, JS_ERROR_SYNTAX, "a name to declare was expected");

        declaration = jsNode(p, JS_NODE_DECLARATION);

        if (!declaration || !jsTokenText(p, declaration))
            return 0;

        jsAdvance(p);

        if (jsIsPunct(p, JS_P_ASSIGN))
        {
            jsAdvance(p);
            declaration->a = jsAssignment(p);

            if (!declaration->a)
                return 0;
        }

        jsAppend(&list, declaration);

        if (!jsIsPunct(p, JS_P_COMMA))
            break;

        jsAdvance(p);
    }

    if (node)
        node->first = list.first;

    return node;
}

/* Statements until close, or the end when close is JS_P_NONE. */
static int jsStatements(JsParser *p, JsPunct close, JsList *list)
{
    JsNode *statement;

    while (!p->hasFailed && p->token.type != JS_TOK_END && !jsIsPunct(p, close) &&
           !(close == JS_P_RBRACE && (jsIsKeyword(p, JS_KW_CASE) || jsIsKeyword(p, JS_KW_DEFAULT))))
    {
        statement = jsStatement(p);

        if (!statement)
            return 0;

        jsAppend(list, statement);
    }

    return !p->hasFailed;
}

static JsNode *jsBlock(JsParser *p)
{
    JsNode *node = jsNode(p, JS_NODE_BLOCK);
    JsList list = { 0, 0 };

    jsAdvance(p);

    if (!node || !jsStatements(p, JS_P_RBRACE, &list) || !jsExpect(p, JS_P_RBRACE, "a '}' was expected"))
        return 0;

    node->first = list.first;
    return node;
}

static JsNode *jsIf(JsParser *p)
{
    JsNode *node = jsNode(p, JS_NODE_IF);

    jsAdvance(p);

    if (!node || !jsExpect(p, JS_P_LPAREN, "a '(' after if was expected"))
        return 0;

    node->a = jsExpression(p);

    if (!node->a || !jsExpect(p, JS_P_RPAREN, "a ')' after if's test was expected"))
        return 0;

    node->b = jsStatement(p);

    if (!node->b)
        return 0;

    if (jsIsKeyword(p, JS_KW_ELSE))
    {
        jsAdvance(p);
        node->c = jsStatement(p);

        if (!node->c)
            return 0;
    }

    return node;
}

/* for (init; test; update) body: the three may each be left out. */
static JsNode *jsFor(JsParser *p)
{
    JsNode *node = jsNode(p, JS_NODE_FOR);
    JsNode *init = 0;

    jsAdvance(p);

    if (!node || !jsExpect(p, JS_P_LPAREN, "a '(' after for was expected"))
        return 0;

    if (jsIsKeyword(p, JS_KW_VAR) || jsIsKeyword(p, JS_KW_LET) || jsIsKeyword(p, JS_KW_CONST))
    {
        init = jsVar(p);
    }
    else if (!jsIsPunct(p, JS_P_SEMICOLON))
    {
        init = jsNode(p, JS_NODE_EXPRESSION);

        if (init)
            init->a = jsExpression(p);

        if (init && !init->a)
            return 0;
    }

    if (p->hasFailed || !jsExpect(p, JS_P_SEMICOLON, "a ';' after for's start was expected"))
        return 0;

    node->a = init;

    if (!jsIsPunct(p, JS_P_SEMICOLON))
        node->b = jsExpression(p);

    if (p->hasFailed || !jsExpect(p, JS_P_SEMICOLON, "a ';' after for's test was expected"))
        return 0;

    if (!jsIsPunct(p, JS_P_RPAREN))
        node->c = jsExpression(p);

    if (p->hasFailed || !jsExpect(p, JS_P_RPAREN, "a ')' closing for was expected"))
        return 0;

    node->d = jsStatement(p);

    if (!node->d)
        return 0;

    return node;
}

static JsNode *jsWhile(JsParser *p)
{
    JsNode *node = jsNode(p, JS_NODE_WHILE);

    jsAdvance(p);

    if (!node || !jsExpect(p, JS_P_LPAREN, "a '(' after while was expected"))
        return 0;

    node->a = jsExpression(p);

    if (!node->a || !jsExpect(p, JS_P_RPAREN, "a ')' after while's test was expected"))
        return 0;

    node->d = jsStatement(p);

    if (!node->d)
        return 0;

    return node;
}

static JsNode *jsSwitch(JsParser *p)
{
    JsNode *node = jsNode(p, JS_NODE_SWITCH);
    JsNode *clause;
    JsList cases = { 0, 0 };
    JsList body;
    int hasDefault = 0;

    jsAdvance(p);

    if (!node || !jsExpect(p, JS_P_LPAREN, "a '(' after switch was expected"))
        return 0;

    node->a = jsExpression(p);

    if (!node->a || !jsExpect(p, JS_P_RPAREN, "a ')' after switch's value was expected") ||
        !jsExpect(p, JS_P_LBRACE, "a '{' opening switch's cases was expected"))
        return 0;

    while (!p->hasFailed && !jsIsPunct(p, JS_P_RBRACE))
    {
        clause = jsNode(p, JS_NODE_CASE);

        if (!clause)
            return 0;

        if (jsIsKeyword(p, JS_KW_CASE))
        {
            jsAdvance(p);
            clause->a = jsExpression(p);

            if (!clause->a)
                return 0;
        }
        else if (jsIsKeyword(p, JS_KW_DEFAULT) && !hasDefault)
        {
            hasDefault = 1;
            jsAdvance(p);
        }
        else
        {
            return jsFail(p, JS_ERROR_SYNTAX, "a case or one default was expected");
        }

        if (!jsExpect(p, JS_P_COLON, "a ':' after a case was expected"))
            return 0;

        body.first = 0;
        body.last = 0;

        if (!jsStatements(p, JS_P_RBRACE, &body))
            return 0;

        clause->first = body.first;
        jsAppend(&cases, clause);
    }

    if (!jsExpect(p, JS_P_RBRACE, "a '}' closing switch was expected"))
        return 0;

    node->first = cases.first;
    return node;
}

static JsNode *jsKeywordStatement(JsParser *p)
{
    JsNode *node;

    switch (p->token.keyword)
    {
    case JS_KW_VAR:
    case JS_KW_LET:
    case JS_KW_CONST:
        node = jsVar(p);

        if (!node || !jsSemicolon(p))
            return 0;

        return node;

    case JS_KW_IF:
        return jsIf(p);

    case JS_KW_FOR:
        return jsFor(p);

    case JS_KW_WHILE:
        return jsWhile(p);

    case JS_KW_SWITCH:
        return jsSwitch(p);

    case JS_KW_BREAK:
        node = jsNode(p, JS_NODE_BREAK);
        jsAdvance(p);

        if (!node || !jsSemicolon(p))
            return 0;

        return node;

    case JS_KW_THROW:
        node = jsNode(p, JS_NODE_THROW);
        jsAdvance(p);

        /* 7.9.1: throw and its expression on one line */
        if (p->token.isAfterNewline)
            return jsFail(p, JS_ERROR_SYNTAX, "a line ends after throw");

        if (!node)
            return 0;

        node->a = jsExpression(p);

        if (!node->a || !jsSemicolon(p))
            return 0;

        return node;

    default:
        return 0;
    }
}

static JsNode *jsStatement(JsParser *p)
{
    JsNode *node = 0;

    if (!jsEnter(p))
        return 0;

    if (jsIsPunct(p, JS_P_LBRACE))
    {
        node = jsBlock(p);
    }
    else if (jsIsPunct(p, JS_P_SEMICOLON))
    {
        node = jsNode(p, JS_NODE_EMPTY);
        jsAdvance(p);
    }
    else if (p->token.type == JS_TOK_KEYWORD && p->token.keyword > JS_KW_UNSUPPORTED)
    {
        return jsFail(p, JS_ERROR_SYNTAX, "a keyword no DDF uses, which this interpreter does not support");
    }
    else if (p->token.type == JS_TOK_KEYWORD && p->token.keyword != JS_KW_NEW && p->token.keyword != JS_KW_TRUE &&
             p->token.keyword != JS_KW_FALSE && p->token.keyword != JS_KW_NULL)
    {
        node = jsKeywordStatement(p);

        if (!node)
            return jsFail(p, JS_ERROR_SYNTAX, "a statement was expected");
    }
    else
    {
        node = jsNode(p, JS_NODE_EXPRESSION);

        if (node)
            node->a = jsExpression(p);

        if (!node || !node->a || !jsSemicolon(p))
            return 0;
    }

    jsLeave(p);

    if (p->hasFailed)
        return 0;

    return node;
}

DcStatus Js_Compile(const char *source, uint32_t length, Arena *arena, const JsProgram **out, JsError *error)
{
    ArenaMark mark = Arena_Mark(arena);
    uint32_t refusedBefore = arena->refused;
    JsProgram *program;
    JsNode *body;
    JsParser p;
    JsList list = { 0, 0 };

    Dc_memset(&p, 0, sizeof(p));
    Dc_memset(error, 0, sizeof(*error));
    p.arena = arena;
    p.error = error;
    JsLex_Init(&p.lexer, source, length);
    jsAdvance(&p);
    body = jsNode(&p, JS_NODE_PROGRAM);
    program = (JsProgram *)Arena_Alloc(arena, (uint32_t)sizeof(JsProgram), ARENA_ALIGN_MAX);

    if (!program)
        jsFail(&p, JS_ERROR_LIMIT, "no room for the program");

    if (body && program && jsStatements(&p, JS_P_NONE, &list) && p.token.type != JS_TOK_END)
        jsFail(&p, JS_ERROR_SYNTAX, "a statement was expected");

    if (p.hasFailed)
    {
        Arena_Rewind(arena, mark);

        if (arena->refused != refusedBefore)
            return DC_ERR_NO_SPACE;

        return DC_ERR_INVALID;
    }

    body->first = list.first;
    program->body = body;
    program->source = source;
    *out = program;
    return DC_OK;
}
