/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef REST_RULES_H
#define REST_RULES_H

/* /rules' objects as legacy's rest_rules.cpp writes them, from the rules (rule.h); each row
   against legacy's in docs/internal/http-parity.md. Pure. */

#include <stdint.h>
#include "json_write.h"
#include "rest_api.h"
#include "rule.h"

#define REST_RULES_RAW_MAX 400              /* a name's or a status' JSON as the call wrote it */

/* A call's body read: the rule it gives, its lists as legacy writes them, and a PUT's name and
   status as written, of its success. */
typedef struct RestRulesBody
{
    RuleInput input;
    char conditions[RULE_TEXT_MAX];
    char actions[RULE_TEXT_MAX];
    char nameRaw[REST_RULES_RAW_MAX];
    uint32_t nameRawLength;
    char statusRaw[REST_RULES_RAW_MAX];
    uint32_t statusRawLength;
} RestRulesBody;

/* GET /rules/<id> as legacy's getRule: actions, conditions (each value as text), created,
   etag, lasttriggered ("none" before one), name, owner (this run's rules': a kept row's is
   never read), periodic, status, timestriggered. 0 for no such rule. */
int RestRules_Rule(const Rules *rules, uint16_t id, JsonWrite *out);

/* GET /rules: each rule by its id, a QMap's order of the ids' text; {} for none. */
void RestRules_List(const Rules *rules, JsonWrite *out);

/* POST /rules' body read as legacy's createRule checks it: name (1 to 64), 1 to 8 conditions
   and actions (5, 11), status, periodic; actions of a resource legacy takes (608), a method of
   PUT, POST, DELETE or GET (7), a body of JSON (2), no webhook (608); conditions of an item
   there is (607). 1 and *out; else 0, the answer its first error, as legacy's. */
int RestRules_ReadMake(const Rules *rules, const char *body, uint32_t length, RestRulesBody *out, RestAnswer *answer);

/* PUT /rules/<id>'s body read as legacy's updateRule checks it: a key it has not (6), then
   POST's checks of each key given; status enabled without it, as legacy's. 1 and *out; else 0,
   the answer its first error. */
int RestRules_ReadSet(const Rules *rules, uint16_t id, const char *body, uint32_t length, RestRulesBody *out,
                      RestAnswer *answer);

/* The PUT's success, as legacy's: one holding each key's value as given, in the order of
   actions, conditions, name and status; periodic none. */
void RestRules_SetAnswer(uint16_t id, const RestRulesBody *body, RestAnswer *answer);

#endif /* REST_RULES_H */
