/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* vgor check, through the run the program's main calls, its exit status checked. Library
   files pass. A file the format refuses, or one with a problem, makes it answer refused,
   also beside a good one. A file that is not there, no file, or a command it does not know
   is a wrong command. */

#include "check.h"
#include "pl.h"
#include "vgor.h"

static CheckCases s_cases;

/* The first case of a conformance file, written to a file of the build's. */
static int testCaseFile(const char *cases, const char *path)
{
    return Check_Cases(cases, &s_cases) && s_cases.count > 0 &&
           Pl_WriteFile(path, s_cases.cases[0].octets, s_cases.cases[0].length, 0) == DC_OK;
}

int main(void)
{
    char good[PL_PATH_MAX];
    char other[PL_PATH_MAX];
    const char *checkGood[3];
    const char *checkTwo[4];
    const char *checkRefused[3];
    const char *checkProblem[3];
    const char *checkMissing[3] = { "vgor", "check", "no-such-file.grph" };
    const char *checkNothing[2] = { "vgor", "check" };
    const char *unknown[2] = { "vgor", "draw" };
    const char *bare[1] = { "vgor" };

    CHECK(Pl_PathJoin(good, sizeof(good), VGOR_TREE_ROOT, "graphics/plan/ground.grph") == DC_OK &&
              Pl_PathJoin(other, sizeof(other), VGOR_TREE_ROOT, "graphics/light/bulb-e27.grph") == DC_OK,
          "two library files named");
    CHECK(testCaseFile("refused.txt", "vgor_check_refused.grph") && testCaseFile("problems.txt", "vgor_check_problem.grph"),
          "a refused file and a file with a problem written");

    checkGood[0] = "vgor";
    checkGood[1] = "check";
    checkGood[2] = good;
    checkTwo[0] = "vgor";
    checkTwo[1] = "check";
    checkTwo[2] = other;
    checkTwo[3] = "vgor_check_refused.grph";
    checkRefused[0] = "vgor";
    checkRefused[1] = "check";
    checkRefused[2] = "vgor_check_refused.grph";
    checkProblem[0] = "vgor";
    checkProblem[1] = "check";
    checkProblem[2] = "vgor_check_problem.grph";

    CHECK(Vgor_Run(3, checkGood) == VGOR_EXIT_DONE, "a library file passes");
    CHECK(Vgor_Run(3, checkRefused) == VGOR_EXIT_REFUSED, "a file the format refuses: refused");
    CHECK(Vgor_Run(3, checkProblem) == VGOR_EXIT_REFUSED, "a file with a problem: refused");
    CHECK(Vgor_Run(4, checkTwo) == VGOR_EXIT_REFUSED, "a good file and a refused one: refused");
    CHECK(Vgor_Run(3, checkMissing) == VGOR_EXIT_WRONG, "a file that is not there: a wrong command");
    CHECK(Vgor_Run(2, checkNothing) == VGOR_EXIT_WRONG, "no file: a wrong command");
    CHECK(Vgor_Run(2, unknown) == VGOR_EXIT_WRONG, "a command not known: a wrong command");
    CHECK(Vgor_Run(1, bare) == VGOR_EXIT_WRONG, "no command: a wrong command");

    (void)Pl_FileRemove("vgor_check_refused.grph");
    (void)Pl_FileRemove("vgor_check_problem.grph");
    return Check_Finish("vgor.check");
}
