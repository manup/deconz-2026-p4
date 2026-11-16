/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef JS_LEX_H
#define JS_LEX_H

/* The tokens of the DDF JavaScript (docs/plan.md D26, ECMA-262 5.1 clause 7): what the
   DDFs use and the keywords they must not, so that one is refused rather than read as
   a name. Every token says whether a line ended before it, which is what automatic
   semicolon insertion asks (7.9). A slash is always division: no DDF has a regular
   expression. A string's escapes are kept as written; js_parse.c reads them out. */

#include <stdint.h>
#include "dc_status.h"

typedef enum JsTokenType
{
    JS_TOK_END = 0,
    JS_TOK_NUMBER,
    JS_TOK_STRING,
    JS_TOK_NAME,
    JS_TOK_KEYWORD,
    JS_TOK_PUNCT,
    JS_TOK_ERROR
} JsTokenType;

/* Keywords, the ones the DDFs use first; those after JS_KW_UNSUPPORTED are refused. */
typedef enum JsKeyword
{
    JS_KW_NONE = 0,
    JS_KW_VAR, JS_KW_LET, JS_KW_CONST, JS_KW_IF, JS_KW_ELSE, JS_KW_FOR, JS_KW_WHILE, JS_KW_SWITCH, JS_KW_CASE,
    JS_KW_DEFAULT, JS_KW_BREAK, JS_KW_THROW, JS_KW_NEW, JS_KW_TRUE, JS_KW_FALSE, JS_KW_NULL, JS_KW_IN,
    JS_KW_UNSUPPORTED,
    JS_KW_DO, JS_KW_CONTINUE, JS_KW_FUNCTION, JS_KW_RETURN, JS_KW_TRY, JS_KW_CATCH, JS_KW_FINALLY, JS_KW_TYPEOF,
    JS_KW_INSTANCEOF, JS_KW_DELETE, JS_KW_VOID, JS_KW_THIS, JS_KW_WITH, JS_KW_CLASS, JS_KW_DEBUGGER
} JsKeyword;

/* Punctuators, by their own text. */
typedef enum JsPunct
{
    JS_P_NONE = 0,
    JS_P_LBRACE, JS_P_RBRACE, JS_P_LPAREN, JS_P_RPAREN, JS_P_LBRACKET, JS_P_RBRACKET, JS_P_DOT, JS_P_SEMICOLON,
    JS_P_COMMA, JS_P_COLON, JS_P_QUESTION,
    JS_P_LT, JS_P_GT, JS_P_LE, JS_P_GE, JS_P_EQ, JS_P_NE, JS_P_SEQ, JS_P_SNE,
    JS_P_PLUS, JS_P_MINUS, JS_P_STAR, JS_P_SLASH, JS_P_PERCENT, JS_P_INC, JS_P_DEC,
    JS_P_SHL, JS_P_SHR, JS_P_USHR, JS_P_AND, JS_P_OR, JS_P_XOR, JS_P_NOT, JS_P_TILDE, JS_P_ANDAND, JS_P_OROR,
    JS_P_ASSIGN, JS_P_PLUS_ASSIGN, JS_P_MINUS_ASSIGN, JS_P_STAR_ASSIGN, JS_P_SLASH_ASSIGN, JS_P_PERCENT_ASSIGN,
    JS_P_SHL_ASSIGN, JS_P_SHR_ASSIGN, JS_P_USHR_ASSIGN, JS_P_AND_ASSIGN, JS_P_OR_ASSIGN, JS_P_XOR_ASSIGN
} JsPunct;

typedef struct JsToken
{
    JsTokenType type;
    uint32_t start;                 /* offset in the source */
    uint32_t length;
    int isAfterNewline;             /* a line terminator came between it and the token before */
    JsKeyword keyword;
    JsPunct punct;
    double number;
    const char *error;              /* why a JS_TOK_ERROR is one */
} JsToken;

typedef struct JsLexer
{
    const char *source;
    uint32_t length;
    uint32_t at;
} JsLexer;

void JsLex_Init(JsLexer *lexer, const char *source, uint32_t length);
/* The next token; JS_TOK_END at the end, JS_TOK_ERROR with error set for what is none. */
void JsLex_Next(JsLexer *lexer, JsToken *token);

#endif /* JS_LEX_H */
