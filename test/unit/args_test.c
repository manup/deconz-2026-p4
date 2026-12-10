/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/app/args: every option, its defaults, deCONZ v2's options, and what is refused. */

#include "dc_mem.h"
#include "harness.h"
#include "args.h"

static AppArgs s_args;
static int s_bad;

static DcStatus testParse(int argc, const char *const *argv)
{
    return Args_Parse(argc, (char **)argv, &s_args, &s_bad);
}

static void testDefaults(void)
{
    static const char *const argv[] = { "deconz" };

    CHECK(testParse(1, argv) == DC_OK, "no option is fine");
    CHECK(!s_args.appdata && !s_args.dev && !s_args.hasNoNetwork && s_args.channel == 0 && s_args.permitSeconds == 0 &&
              !s_args.httpRoot && !s_args.graphicsRoot,
          "and leaves every choice to its default");
    CHECK(s_args.httpPort == ARGS_HTTP_PORT && !s_args.httpListen && s_args.upnp == 1,
          "the REST API and the web app on 8080, every address; no port of the web app's own; SSDP on");
}

static void testOptions(void)
{
    static const char *const argv[] = { "deconz", "--appdata=/tmp/d", "--dev=usb-serial:DE1948474", "--channel=25",
                                        "--ddf-root=/opt/ddf", "--graphics-root=/opt/graphics", "--http-root=/opt/app" };
    static const char *const none[] = { "deconz", "--dev=none" };

    CHECK(testParse(7, argv) == DC_OK, "the options are taken");
    CHECK(Dc_streq(s_args.appdata, "/tmp/d"), "--appdata names the data directory");
    CHECK(Dc_streq(s_args.dev, "usb-serial:DE1948474") && !s_args.hasNoNetwork, "--dev the RCP, as zbstack names one");
    CHECK(s_args.channel == 25, "--channel a new network's channel");
    CHECK(Dc_streq(s_args.ddfRoot, "/opt/ddf"), "--ddf-root the program's own DDFs, as deCONZ v2 names it");
    CHECK(Dc_streq(s_args.graphicsRoot, "/opt/graphics"), "--graphics-root the graphic files that come with it");
    CHECK(Dc_streq(s_args.httpRoot, "/opt/app"), "--http-root the web app, as deCONZ v2 names it");
    CHECK(testParse(2, none) == DC_OK && s_args.hasNoNetwork, "--dev=none runs without a network");
}

static void testChannels(void)
{
    static const char *const low[] = { "deconz", "--channel=11" };
    static const char *const high[] = { "deconz", "--channel=26" };
    static const char *const refused[] = { "--channel=10", "--channel=27", "--channel=", "--channel=011", "--channel=1a",
                                           "--channel=-11", "--channel=+15", "--channel=150" };
    const char *argv[2];
    uint32_t i;
    int isRefused = 1;

    CHECK(testParse(2, low) == DC_OK && s_args.channel == 11, "channel 11, the lowest, is taken");
    CHECK(testParse(2, high) == DC_OK && s_args.channel == 26, "and 26, the highest");

    argv[0] = "deconz";

    for (i = 0; i < sizeof(refused) / sizeof(refused[0]); i++)
    {
        argv[1] = refused[i];

        if (testParse(2, argv) != DC_ERR_INVALID || s_bad != 1)
            isRefused = 0;
    }

    CHECK(isRefused, "anything but a decimal channel of 11 to 26 is refused, naming the argument");
}

static void testPermitJoin(void)
{
    static const char *const closed[] = { "deconz", "--permit-join=0" };
    static const char *const longest[] = { "deconz", "--permit-join=254" };
    static const char *const refused[] = { "--permit-join=255", "--permit-join=", "--permit-join=060",
                                           "--permit-join=-1", "--permit-join=1000", "--permit-join=6o" };
    const char *argv[2];
    uint32_t i;
    int isRefused = 1;

    CHECK(testParse(2, closed) == DC_OK && s_args.permitSeconds == 0, "--permit-join=0 keeps joining closed");
    CHECK(testParse(2, longest) == DC_OK && s_args.permitSeconds == 254, "and 254 s is the longest it opens");

    argv[0] = "deconz";

    for (i = 0; i < sizeof(refused) / sizeof(refused[0]); i++)
    {
        argv[1] = refused[i];

        if (testParse(2, argv) != DC_ERR_INVALID || s_bad != 1)
            isRefused = 0;
    }

    CHECK(isRefused, "anything but a decimal of 0 to 254 is refused: 255 would open joining for ever");
}

static void testHttp(void)
{
    static const char *const argv[] = { "deconz", "--http-port=8088", "--http-listen=192.168.1.5" };
    static const char *const off[] = { "deconz", "--http-port=0" };
    static const char *const refused[] = { "--http-port=65536", "--http-port=", "--http-port=08080",
                                           "--http-port=-1", "--http-port=80a0", "--http-listen=",
                                           "--webapp-port=3700", "--webapp-listen=0.0.0.0", "--upnp=256",
                                           "--upnp=" };
    const char *one[2];
    uint32_t i;
    int isRefused = 1;

    CHECK(testParse(3, argv) == DC_OK && s_args.httpPort == 8088 && Dc_streq(s_args.httpListen, "192.168.1.5"),
          "--http-port and --http-listen are taken");
    CHECK(testParse(2, off) == DC_OK && s_args.httpPort == 0, "--http-port=0: no port");

    one[0] = "deconz";

    for (i = 0; i < sizeof(refused) / sizeof(refused[0]); i++)
    {
        one[1] = refused[i];

        if (testParse(2, one) != DC_ERR_INVALID || s_bad != 1)
            isRefused = 0;
    }

    CHECK(isRefused, "a port past 65535, with a leading zero or not decimal, an empty address, the web app's "
          "port of its own, which is no more, and --upnp past 255 or empty are refused");
}

static void testBaud(void)
{
    static const char *const argv[] = { "deconz", "--dev=/dev/ttyAMA0", "--baudrate=57600" };
    static const char *const refused[] = { "--baudrate=", "--baudrate=0", "--baudrate=057600", "--baudrate=57601",
                                           "--baudrate=1000000", "--baudrate=5760a", "--baudrate=-57600" };
    const char *one[2];
    uint32_t i;
    int isRefused = 1;

    CHECK(testParse(3, argv) == DC_OK && s_args.baud == 57600 && s_args.deconzV2Ignored == 0,
          "deCONZ v2's --baudrate is taken, a RaspBee I's 57600");

    one[0] = "deconz";

    for (i = 0; i < sizeof(refused) / sizeof(refused[0]); i++)
    {
        one[1] = refused[i];

        if (testParse(2, one) != DC_ERR_INVALID || s_bad != 1)
            isRefused = 0;
    }

    CHECK(isRefused, "a rate the RCP's link does not take is refused, not run at its default");
}

static void testPan(void)
{
    static const char *const argv[] = { "deconz", "--channel=11", "--pan=0x4b1d" };
    static const char *const upper[] = { "deconz", "--pan=0X4B1D" };
    static const char *const refused[] = { "--pan=", "--pan=4b1d", "--pan=0x", "--pan=0x0000", "--pan=0xffff",
                                           "--pan=0x4b1", "--pan=0x4b1d0", "--pan=0x4g1d", "--pan=19229" };
    const char *one[2];
    uint32_t i;
    int isRefused = 1;

    CHECK(testParse(3, argv) == DC_OK && s_args.channel == 11 && s_args.panId == 0x4b1d,
          "a new network's channel and PAN are taken");
    CHECK(testParse(2, upper) == DC_OK && s_args.panId == 0x4b1d, "in capitals too");

    one[0] = "deconz";

    for (i = 0; i < sizeof(refused) / sizeof(refused[0]); i++)
    {
        one[1] = refused[i];

        if (testParse(2, one) != DC_ERR_INVALID || s_bad != 1)
            isRefused = 0;
    }

    CHECK(isRefused, "a PAN is 0x and four hex digits, neither 0 nor the broadcast 0xffff");
}

static void testDeconzV2Options(void)
{
    static const char *const argv[] = { "deCONZ", "-platform", "minimal", "--http-port=80", "--ws-port=443",
                                        "--dbg-info=1", "--dbg-aps=2", "--auto-connect=1", "--upnp=0" };
    static const char *const dangling[] = { "deCONZ", "-platform" };

    CHECK(testParse(9, argv) == DC_OK, "a deCONZ v2 service file's options are accepted");
    CHECK(s_args.deconzV2Ignored == 5 && s_args.httpPort == 80 && s_args.upnp == 0,
          "and counted as ignored, -platform with its value; --http-port and --upnp taken");
    CHECK(testParse(2, dangling) == DC_ERR_INVALID, "-platform with no value is refused");
}

static void testRefused(void)
{
    static const char *const unknown[] = { "deconz", "--appdata=/x", "--frobnicate" };
    static const char *const empty[] = { "deconz", "--appdata=" };
    static const char *const bare[] = { "deconz", "--dev" };
    static const char *const prefix[] = { "deconz", "--devx=1" };

    CHECK(testParse(3, unknown) == DC_ERR_INVALID && s_bad == 2, "an option not known is refused, by its index");
    CHECK(testParse(2, empty) == DC_ERR_INVALID, "an empty directory is refused");
    CHECK(testParse(2, bare) == DC_ERR_INVALID, "an option without its value is refused");
    CHECK(testParse(2, prefix) == DC_ERR_INVALID, "a name that only starts like an option is refused");
}

static void testHelpVersion(void)
{
    static const char *const argv[] = { "deconz", "--version", "--help" };

    CHECK(testParse(3, argv) == DC_OK && s_args.isHelp && s_args.isVersion, "--help and --version");
}

int main(void)
{
    testDefaults();
    testOptions();
    testChannels();
    testPermitJoin();
    testHttp();
    testBaud();
    testPan();
    testDeconzV2Options();
    testRefused();
    testHelpVersion();
    return Harness_Finish("args");
}
