/* SPDX-License-Identifier: Apache-2.0 */
#ifndef NE302_EDGEZ_DEVICE_H
#define NE302_EDGEZ_DEVICE_H
#include "device_port.h"
/* Serial CLI: edgez start <server IPv4> <endpoint>, edgez stop. */
int edgez_device_cmd(int argc, char **argv);
#endif
