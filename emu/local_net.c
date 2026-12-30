/**
 * File: local_net.c
 * Author: Diego Parrilla Santamaría
 * Date: December 2026
 * Copyright: 2026 - GOODDATA LABS SL
 * Description: The network's demos with their files where `-O url=` says, and
 * `-O room=` for one: the checks have a server of their own, which fails in
 * every way.
 */

#include "mdfw.h"

#define NETDEMO_BASE mdfw_option("url")
#define NETDEMO_ROOM (uint32_t)strtoul(mdfw_option("room"), NULL, 10)
#define NETDEMO_BODY 0x20000U
#include <stdlib.h>

#include "../rp/src/netdemo.c"
