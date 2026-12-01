/*
 * Copyright (c) 2026 dresden elektronik ingenieurtechnik gmbh.
 * All rights reserved.
 *
 * The software in this package is published under the terms of the BSD
 * style license a copy of which has been included with this distribution in
 * the LICENSE.txt file.
 *
 */

/* src/rest/rest_socket: a socket's command, the kinds it turns on and off, and each
   socket's kinds kept by its tag. */

#include "harness.h"
#include "rest_socket.h"

static void testCommands(void)
{
    uint8_t on = 0xff;
    uint8_t off = 0xff;

    CHECK(RestSocket_Command(DC_STR("{\"aps\": true}"), &on, &off) && on == REST_SOCKET_APS && off == 0,
          "{\"aps\": true}: the APS events on");
    CHECK(RestSocket_Command(DC_STR("{\"aps\":false}"), &on, &off) && on == 0 && off == REST_SOCKET_APS,
          "{\"aps\": false}: off");
    CHECK(RestSocket_Command(DC_STR("{\"graphics\": true}"), &on, &off) && on == REST_SOCKET_GRAPHICS && off == 0,
          "{\"graphics\": true}: the graphic files' changes on");
    CHECK(RestSocket_Command(DC_STR("{\"graphics\": true, \"aps\": false}"), &on, &off) && on == REST_SOCKET_GRAPHICS &&
              off == REST_SOCKET_APS,
          "one on and the other off in one");
    CHECK(!RestSocket_Command(DC_STR("{\"aps\": 1}"), &on, &off) &&
              !RestSocket_Command(DC_STR("{\"aps\": \"true\"}"), &on, &off) &&
              !RestSocket_Command(DC_STR("{\"other\": true}"), &on, &off) && !RestSocket_Command(DC_STR("aps"), &on, &off) &&
              !RestSocket_Command(DC_STR("{\"aps\": tru}"), &on, &off) && !RestSocket_Command(DC_STR(""), &on, &off) &&
              !RestSocket_Command(DC_STR("{\"graphics\": true, \"aps\": 0}"), &on, &off),
          "anything else: no command");
}

static void testKinds(void)
{
    RestSockets sockets;

    RestSockets_Init(&sockets);
    CHECK(RestSockets_Apply(&sockets, 0x00030001u, REST_SOCKET_APS, 0) == REST_SOCKET_APS, "a socket asks for one");
    CHECK(RestSockets_Apply(&sockets, 0x00030001u, REST_SOCKET_GRAPHICS, 0) == (REST_SOCKET_APS | REST_SOCKET_GRAPHICS),
          "then the other: both");
    CHECK(RestSockets_Apply(&sockets, 0x00030001u, 0, REST_SOCKET_APS) == REST_SOCKET_GRAPHICS, "one turned off");
    CHECK(RestSockets_Apply(&sockets, 0x00030002u, REST_SOCKET_APS, 0) == REST_SOCKET_APS,
          "a later connection in the same place starts with none of the last's");
    CHECK(RestSockets_Apply(&sockets, 0x00040001u, 0, 0) == 0, "another place: its own");
}

int main(void)
{
    testCommands();
    testKinds();
    return Harness_Finish("rest_socket");
}
