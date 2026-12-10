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
#include "dc_str.h"
#include "args.h"
#include "u_sstream_ex.h"

#define ARGS_PREFIX_MAX 32              /* the longest prefix an option is known by */

/* deCONZ v2's options with a value that this tree does not use */
static const char *const s_deconzV2Options[] = {
    "--ws-port", "--auto-connect"
};

/* The rates the RCP's serial link takes (phoscon_zbstack's port), so a rate mistyped is refused
   rather than run at the link's default. */
static const uint32_t s_bauds[] = { 9600, 19200, 38400, 57600, 115200, 230400, 460800, 921600 };

/* The value of "--name=value" when arg is that option: 0 when it is another. */
static const char *argsValue(const char *arg, const char *name)
{
    uint32_t len = Dc_strnlen(name, 32);

    if (Dc_strnlen(arg, len) != len || Dc_memcmp(arg, name, len) != 0 || arg[len] != '=')
        return 0;

    return arg + len + 1;
}

static int argsStartsWith(const char *arg, const char *prefix)
{
    return DcStr_StartsWith(DcStr_Bounded(arg, ARGS_PREFIX_MAX), DcStr_Bounded(prefix, ARGS_PREFIX_MAX));
}

/* A number of min to max in decimal, at most digits long and without a leading zero, nothing else. */
static int argsDecimal(const char *value, uint32_t digits, uint32_t min, uint32_t max, uint8_t *out)
{
    uint32_t length = Dc_strnlen(value, digits + 1);
    unsigned long long number;
    const char *end;
    int err;

    if (length > digits || (value[0] == '0' && length > 1))
        return 0;

    number = U_strtou64(value, length, 10, &end, &err);

    if (err != 0 || end != value + length || number < min || number > max)
        return 0;

    *out = (uint8_t)number;
    return 1;
}

static int argsBaud(const char *value, uint32_t *out)
{
    uint32_t length = Dc_strnlen(value, 8);
    unsigned long long number;
    const char *end;
    uint32_t i;
    int err;

    if (length == 0 || length > 7 || value[0] == '0')
        return 0;

    number = U_strtou64(value, length, 10, &end, &err);

    if (err != 0 || end != value + length)
        return 0;

    for (i = 0; i < sizeof(s_bauds) / sizeof(s_bauds[0]); i++)
    {
        if (number == s_bauds[i])
        {
            *out = s_bauds[i];
            return 1;
        }
    }

    return 0;
}

/* A PAN as 0x and four hex digits, 0x0001 to 0xfffe: 0xffff is the broadcast PAN. */
static int argsPan(const char *value, uint16_t *out)
{
    unsigned long long number;
    const char *end;
    int err;

    if (Dc_strnlen(value, 7) != 6 || value[0] != '0' || (value[1] != 'x' && value[1] != 'X'))
        return 0;

    number = U_strtou64(value + 2, 4, 16, &end, &err);

    if (err != 0 || end != value + 6 || number == 0 || number == 0xffff)
        return 0;

    *out = (uint16_t)number;
    return 1;
}

static int argsPort(const char *value, uint16_t *out)
{
    uint32_t length = Dc_strnlen(value, 6);
    unsigned long long number;
    const char *end;
    int err;

    if (length == 0 || length > 5 || (value[0] == '0' && length > 1))
        return 0;

    number = U_strtou64(value, length, 10, &end, &err);

    if (err != 0 || end != value + length || number > 65535)
        return 0;

    *out = (uint16_t)number;
    return 1;
}

/* 1, one argument taken, for a value that is not empty; 0 refuses it */
static int argsNonEmpty(const char *value)
{
    if (value[0] == '\0')
        return 0;

    return 1;
}

static int argsIsDeconzV2Option(const char *arg)
{
    uint32_t i;

    if (argsStartsWith(arg, "--dbg-"))
        return 1;

    for (i = 0; i < sizeof(s_deconzV2Options) / sizeof(s_deconzV2Options[0]); i++)
    {
        if (argsValue(arg, s_deconzV2Options[i]))
            return 1;
    }

    return 0;
}

/* One argument, and the next when it is the value of Qt's "-platform"; how many it took, 0 when refused. */
static int argsOne(int argc, char **argv, int i, AppArgs *args)
{
    const char *arg = argv[i];
    const char *value;

    if (Dc_streq(arg, "--help"))
    {
        args->isHelp = 1;
        return 1;
    }

    if (Dc_streq(arg, "--version"))
    {
        args->isVersion = 1;
        return 1;
    }

    value = argsValue(arg, "--appdata");

    if (value)
    {
        args->appdata = value;
        return argsNonEmpty(value);
    }

    value = argsValue(arg, "--dev");

    if (value)
    {
        args->dev = value;
        args->hasNoNetwork = Dc_streq(value, "none");
        return argsNonEmpty(value);
    }

    value = argsValue(arg, "--ddf-root");

    if (value)
    {
        args->ddfRoot = value;
        return argsNonEmpty(value);
    }

    value = argsValue(arg, "--graphics-root");

    if (value)
    {
        args->graphicsRoot = value;
        return argsNonEmpty(value);
    }

    value = argsValue(arg, "--http-root");

    if (value)
    {
        args->httpRoot = value;
        return argsNonEmpty(value);
    }

    value = argsValue(arg, "--channel");

    if (value)
        return argsDecimal(value, 2, ARGS_CHANNEL_MIN, ARGS_CHANNEL_MAX, &args->channel);

    value = argsValue(arg, "--pan");

    if (value)
        return argsPan(value, &args->panId);

    value = argsValue(arg, "--permit-join");

    if (value)
        return argsDecimal(value, 3, 0, ARGS_PERMIT_MAX, &args->permitSeconds);

    value = argsValue(arg, "--baudrate");

    if (value)
        return argsBaud(value, &args->baud);

    value = argsValue(arg, "--http-port");

    if (value)
        return argsPort(value, &args->httpPort);

    value = argsValue(arg, "--upnp");

    if (value)
        return argsDecimal(value, 3, 0, ARGS_UPNP_MAX, &args->upnp);

    value = argsValue(arg, "--http-listen");

    if (value)
    {
        args->httpListen = value;
        return argsNonEmpty(value);
    }

    if (Dc_streq(arg, "-platform") && i + 1 < argc)
    {
        args->deconzV2Ignored++;
        return 2;
    }

    if (argsIsDeconzV2Option(arg))
    {
        args->deconzV2Ignored++;
        return 1;
    }

    return 0;
}

DcStatus Args_Parse(int argc, char **argv, AppArgs *args, int *bad)
{
    int taken;
    int i = 1;

    Dc_memset(args, 0, sizeof(*args));
    args->httpPort = ARGS_HTTP_PORT;
    args->upnp = 1;
    *bad = 0;

    while (i < argc)
    {
        taken = argsOne(argc, argv, i, args);

        if (taken == 0)
        {
            *bad = i;
            return DC_ERR_INVALID;
        }

        i += taken;
    }

    return DC_OK;
}
