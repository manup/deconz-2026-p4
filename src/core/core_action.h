/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

#ifndef CORE_ACTION_H
#define CORE_ACTION_H

/* The core actor's calls as rule_action's sink, every entry set: where a REST write's and a rule's
   or a schedule's effects go. */

#include "rule_action.h"

const RuleActionSink *CoreAction_Sink(void);

#endif /* CORE_ACTION_H */
