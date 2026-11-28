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


/* GET /rules/<id> as legacy's getRule: actions, conditions (each value as text), created,
   etag, lasttriggered ("none" before one), name, owner (this run's rules': a kept row's is
   never read), periodic, status, timestriggered. 0 for no such rule. */
int RestRules_Rule(const Rules *rules, uint16_t id, JsonWrite *out);

/* GET /rules: each rule by its id, a QMap's order of the ids' text; {} for none. */
void RestRules_List(const Rules *rules, JsonWrite *out);

#endif /* REST_RULES_H */
