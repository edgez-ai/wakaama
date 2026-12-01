/* SPDX-License-Identifier: Apache-2.0 */
#ifndef EDGEZ_DEVICE_PORT_H
#define EDGEZ_DEVICE_PORT_H
#include <stddef.h>
#include <stdint.h>
/* All calls run on the single LwM2M thread. Clock must be monotonic. */
int64_t edgez_uptime_ms(void);
/* Cache allocator/release must share the platform's underlying LwM2M heap.
 * Do not call lwm2m_free() from release: it routes borrowed JPEGs here. */
void *edgez_camera_alloc(size_t bytes);
void edgez_camera_release(void *buffer);
/* Capture into owned cache; return 0 or a negative errno. Always release
 * camera resources before return. Leave cache contents unchanged on error. */
int edgez_camera_capture(uint16_t width, uint16_t height,
                         uint8_t *cache, size_t capacity, size_t *length);
#endif
