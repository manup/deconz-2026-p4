/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#include "js_lex.h"
#include "dc_mem.h"
#include "pl.h"

typedef struct JsWord
{
    const char *text;
    JsKeyword keyword;
} JsWord;

static const JsWord s_keywords[] = {
    { "var", JS_KW_VAR }, { "let", JS_KW_LET }, { "const", JS_KW_CONST }, { "if", JS_KW_IF },
    { "else", JS_KW_ELSE }, { "for", JS_KW_FOR }, { "while", JS_KW_WHILE }, { "switch", JS_KW_SWITCH },
    { "case", JS_KW_CASE }, { "default", JS_KW_DEFAULT }, { "break", JS_KW_BREAK }, { "throw", JS_KW_THROW },
    { "new", JS_KW_NEW }, { "true", JS_KW_TRUE }, { "false", JS_KW_FALSE }, { "null", JS_KW_NULL },
    { "in", JS_KW_IN }, { "do", JS_KW_DO }, { "continue", JS_KW_CONTINUE }, { "function", JS_KW_FUNCTION },
    { "return", JS_KW_RETURN }, { "try", JS_KW_TRY }, { "catch", JS_KW_CATCH }, { "finally", JS_KW_FINALLY },
    { "typeof", JS_KW_TYPEOF }, { "instanceof", JS_KW_INSTANCEOF }, { "delete", JS_KW_DELETE },
    { "void", JS_KW_VOID }, { "this", JS_KW_THIS }, { "with", JS_KW_WITH }, { "class", JS_KW_CLASS },
    { "debugger", JS_KW_DEBUGGER }
};

typedef struct JsPunctText
{
    const char *text;
    JsPunct punct;
} JsPunctText;

/* longest first, so that a prefix never wins over the whole */
static const JsPunctText s_puncts[] = {
    { ">>>=", JS_P_USHR_ASSIGN }, { "===", JS_P_SEQ }, { "!==", JS_P_SNE }, { ">>>", JS_P_USHR },
    { "<<=", JS_P_SHL_ASSIGN }, { ">>=", JS_P_SHR_ASSIGN }, { "<=", JS_P_LE }, { ">=", JS_P_GE },
    { "==", JS_P_EQ }, { "!=", JS_P_NE }, { "++", JS_P_INC }, { "--", JS_P_DEC }, { "<<", JS_P_SHL },
    { ">>", JS_P_SHR }, { "&&", JS_P_ANDAND }, { "||", JS_P_OROR }, { "+=", JS_P_PLUS_ASSIGN },
    { "-=", JS_P_MINUS_ASSIGN }, { "*=", JS_P_STAR_ASSIGN }, { "/=", JS_P_SLASH_ASSIGN },
    { "%=", JS_P_PERCENT_ASSIGN }, { "&=", JS_P_AND_ASSIGN }, { "|=", JS_P_OR_ASSIGN }, { "^=", JS_P_XOR_ASSIGN },
    { "{", JS_P_LBRACE }, { "}", JS_P_RBRACE }, { "(", JS_P_LPAREN }, { ")", JS_P_RPAREN }, { "[", JS_P_LBRACKET },
    { "]", JS_P_RBRACKET }, { ".", JS_P_DOT }, { ";", JS_P_SEMICOLON }, { ",", JS_P_COMMA }, { ":", JS_P_COLON },
    { "?", JS_P_QUESTION }, { "<", JS_P_LT }, { ">", JS_P_GT }, { "+", JS_P_PLUS }, { "-", JS_P_MINUS },
    { "*", JS_P_STAR }, { "/", JS_P_SLASH }, { "%", JS_P_PERCENT }, { "&", JS_P_AND }, { "|", JS_P_OR },
    { "^", JS_P_XOR }, { "!", JS_P_NOT }, { "~", JS_P_TILDE }, { "=", JS_P_ASSIGN }
};

static int jsIsDigit(char c)
{
    return c >= '0' && c <= '9';
}

static int jsIsNameStart(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$';
}

static int jsIsNamePart(char c)
{
    return jsIsNameStart(c) || jsIsDigit(c);
}

static int jsHexValue(char c)
{
    if (jsIsDigit(c))
        return c - '0';

    if (c >= 'a' && c <= 'f')
        return c - 'a' + 10;

    if (c >= 'A' && c <= 'F')
        return c - 'A' + 10;

    return -1;
}

/* What is left at `at`, as bytes. */
static uint32_t jsLeft(const JsLexer *lexer)
{
    return lexer->length - lexer->at;
}

static int jsAt(const JsLexer *lexer, uint32_t ahead, char c)
{
    return lexer->at + ahead < lexer->length && lexer->source[lexer->at + ahead] == c;
}

/* U+2028 and U+2029 in UTF-8, the two line terminators beyond LF and CR (7.3). */
static uint32_t jsUnicodeNewline(const JsLexer *lexer)
{
    const uint8_t *s = (const uint8_t *)lexer->source + lexer->at;

    if (jsLeft(lexer) >= 3 && s[0] == 0xe2 && s[1] == 0x80 && (s[2] == 0xa8 || s[2] == 0xa9))
        return 3;

    return 0;
}

/* U+00A0 and U+FEFF in UTF-8, the white space beyond ASCII's a DDF might hold (7.2). */
static uint32_t jsUnicodeSpace(const JsLexer *lexer)
{
    const uint8_t *s = (const uint8_t *)lexer->source + lexer->at;

    if (jsLeft(lexer) >= 2 && s[0] == 0xc2 && s[1] == 0xa0)
        return 2;

    if (jsLeft(lexer) >= 3 && s[0] == 0xef && s[1] == 0xbb && s[2] == 0xbf)
        return 3;

    return 0;
}

/* White space and comments: 1 when a line terminator was among them; -1 for a comment that does not end. */
static int jsSkip(JsLexer *lexer)
{
    int isNewline = 0;
    uint32_t width;
    char c;

    while (lexer->at < lexer->length)
    {
        c = lexer->source[lexer->at];

        if (c == '\n' || c == '\r')
        {
            isNewline = 1;
            lexer->at++;
        }
        else if (c == ' ' || c == '\t' || c == '\v' || c == '\f')
        {
            lexer->at++;
        }
        else if (c == '/' && jsAt(lexer, 1, '/'))
        {
            while (lexer->at < lexer->length && lexer->source[lexer->at] != '\n' && lexer->source[lexer->at] != '\r')
                lexer->at++;
        }
        else if (c == '/' && jsAt(lexer, 1, '*'))
        {
            lexer->at += 2;

            while (lexer->at < lexer->length && !(lexer->source[lexer->at] == '*' && jsAt(lexer, 1, '/')))
            {
                if (lexer->source[lexer->at] == '\n' || lexer->source[lexer->at] == '\r')
                    isNewline = 1;

                lexer->at++;
            }

            if (lexer->at == lexer->length)
                return -1;

            lexer->at += 2;
        }
        else
        {
            width = jsUnicodeNewline(lexer);

            if (width != 0)
            {
                isNewline = 1;
                lexer->at += width;
                continue;
            }

            width = jsUnicodeSpace(lexer);

            if (width == 0)
                break;

            lexer->at += width;
        }
    }

    return isNewline;
}

static void jsError(JsToken *token, const char *why)
{
    token->type = JS_TOK_ERROR;
    token->error = why;
}

static void jsHexNumber(JsLexer *lexer, JsToken *token)
{
    double value = 0;
    uint32_t digits = 0;
    int digit;

    lexer->at += 2;

    while (lexer->at < lexer->length)
    {
        digit = jsHexValue(lexer->source[lexer->at]);

        if (digit < 0)
            break;

        value = value * 16 + digit;
        digits++;
        lexer->at++;
    }

    if (digits == 0)
    {
        jsError(token, "a hex number without digits");
        return;
    }

    token->type = JS_TOK_NUMBER;
    token->number = value;
}

/* DecimalLiteral (7.8.3): digits, a point and digits, an exponent; strtod reads its value. */
static void jsDecimalNumber(JsLexer *lexer, JsToken *token)
{
    uint32_t start = lexer->at;
    uint32_t used = 0;
    uint32_t digits = 0;

    while (lexer->at < lexer->length && jsIsDigit(lexer->source[lexer->at]))
    {
        lexer->at++;
        digits++;
    }

    if (jsAt(lexer, 0, '.'))
    {
        lexer->at++;

        while (lexer->at < lexer->length && jsIsDigit(lexer->source[lexer->at]))
        {
            lexer->at++;
            digits++;
        }
    }

    if (digits != 0 && (jsAt(lexer, 0, 'e') || jsAt(lexer, 0, 'E')))
    {
        lexer->at++;

        if (jsAt(lexer, 0, '+') || jsAt(lexer, 0, '-'))
            lexer->at++;

        if (lexer->at == lexer->length || !jsIsDigit(lexer->source[lexer->at]))
        {
            jsError(token, "an exponent without digits");
            return;
        }

        while (lexer->at < lexer->length && jsIsDigit(lexer->source[lexer->at]))
            lexer->at++;
    }

    if (digits == 0 ||
        Pl_ParseDecimal(lexer->source + start, lexer->at - start, &token->number, &used) != DC_OK ||
        used != lexer->at - start)
    {
        jsError(token, "a number that is none");
        return;
    }

    token->type = JS_TOK_NUMBER;
}

static void jsNumber(JsLexer *lexer, JsToken *token)
{
    if (jsAt(lexer, 0, '0') && (jsAt(lexer, 1, 'x') || jsAt(lexer, 1, 'X')))
        jsHexNumber(lexer, token);
    else
        jsDecimalNumber(lexer, token);

    /* 7.8.3: no name may follow a number directly */
    if (token->type == JS_TOK_NUMBER && lexer->at < lexer->length && jsIsNamePart(lexer->source[lexer->at]))
        jsError(token, "a name right after a number");
}

static void jsString(JsLexer *lexer, JsToken *token)
{
    char quote = lexer->source[lexer->at];
    char c;

    lexer->at++;

    while (lexer->at < lexer->length)
    {
        c = lexer->source[lexer->at];

        if (c == quote)
        {
            lexer->at++;
            token->type = JS_TOK_STRING;
            return;
        }

        if (c == '\n' || c == '\r')
            break;

        /* an escape, a line continuation among them, is the parser's to read */
        if (c == '\\')
        {
            lexer->at++;

            if (jsAt(lexer, 0, '\r') && jsAt(lexer, 1, '\n'))
                lexer->at++;
        }

        lexer->at++;
    }

    jsError(token, "a string that does not end on its line");
}

static void jsName(JsLexer *lexer, JsToken *token)
{
    uint32_t length;
    uint32_t i;

    while (lexer->at < lexer->length && jsIsNamePart(lexer->source[lexer->at]))
        lexer->at++;

    token->type = JS_TOK_NAME;
    length = lexer->at - token->start;

    for (i = 0; i < sizeof(s_keywords) / sizeof(s_keywords[0]); i++)
    {
        if (Dc_strnlen(s_keywords[i].text, 16) == length &&
            Dc_memcmp(s_keywords[i].text, lexer->source + token->start, length) == 0)
        {
            token->type = JS_TOK_KEYWORD;
            token->keyword = s_keywords[i].keyword;
            return;
        }
    }
}

static void jsPunct(JsLexer *lexer, JsToken *token)
{
    uint32_t length;
    uint32_t i;

    for (i = 0; i < sizeof(s_puncts) / sizeof(s_puncts[0]); i++)
    {
        length = Dc_strnlen(s_puncts[i].text, 8);

        if (length <= jsLeft(lexer) && Dc_memcmp(s_puncts[i].text, lexer->source + lexer->at, length) == 0)
        {
            lexer->at += length;
            token->type = JS_TOK_PUNCT;
            token->punct = s_puncts[i].punct;
            return;
        }
    }

    lexer->at++;
    jsError(token, "a character that starts no token");
}

void JsLex_Init(JsLexer *lexer, const char *source, uint32_t length)
{
    lexer->source = source;
    lexer->length = length;
    lexer->at = 0;
}

void JsLex_Next(JsLexer *lexer, JsToken *token)
{
    int skipped = jsSkip(lexer);
    char c;

    Dc_memset(token, 0, sizeof(*token));
    token->isAfterNewline = skipped == 1;
    token->start = lexer->at;

    if (skipped < 0)
    {
        jsError(token, "a comment that does not end");
    }
    else if (lexer->at == lexer->length)
    {
        token->type = JS_TOK_END;
    }
    else
    {
        c = lexer->source[lexer->at];

        if (jsIsDigit(c) || (c == '.' && lexer->at + 1 < lexer->length && jsIsDigit(lexer->source[lexer->at + 1])))
            jsNumber(lexer, token);
        else if (c == '"' || c == '\'')
            jsString(lexer, token);
        else if (jsIsNameStart(c))
            jsName(lexer, token);
        else
            jsPunct(lexer, token);
    }

    token->length = lexer->at - token->start;
}
