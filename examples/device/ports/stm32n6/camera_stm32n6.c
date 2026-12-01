/* SPDX-License-Identifier: Apache-2.0 */
#include "device_port.h"
#include "device_service.h"
#include "camera.h"
#include "mem.h"
#include <errno.h>
#include <string.h>
void *edgez_camera_alloc(size_t bytes) { return hal_mem_alloc(bytes, MEM_LARGE); }
void edgez_camera_release(void *buffer) { hal_mem_free(buffer); }
int edgez_camera_capture(uint16_t width, uint16_t height, uint8_t *cache, size_t capacity, size_t *out_length)
{
    device_t *dev = device_find_pattern("camera", DEV_TYPE_VIDEO);
    pipe_params_t params;
    uint8_t *encoded = NULL;
    int length = 0, rc = -EIO;
    if (!dev || !cache || !out_length) return -ENODEV;
    if (device_service_camera_init() != AICAM_OK) return -EIO;
    int power_rc = camera_edgez_power_on();
    if (power_rc) return power_rc == AICAM_ERROR_BUSY ? -EAGAIN : -EIO;
    if (device_ioctl(dev, CAM_CMD_GET_PIPE1_PARAM, (uint8_t *)&params, sizeof(params))) goto cleanup;
    params.width = width;
    params.height = height;
    if (device_ioctl(dev, CAM_CMD_SET_PIPE1_PARAM, (uint8_t *)&params, sizeof(params))) goto cleanup;
    uint8_t pipe = CAMERA_CTRL_PIPE1_BIT;
    if (device_ioctl(dev, CAM_CMD_SET_PIPE_CTRL, &pipe, sizeof(pipe))) goto cleanup;
    int started = device_service_camera_start();
    if (started == AICAM_OK && device_service_camera_capture(&encoded, &length, AICAM_FALSE, NULL, NULL) == AICAM_OK &&
        length >= 4 && (size_t)length <= capacity && encoded &&
        encoded[0] == 0xff && encoded[1] == 0xd8 && encoded[length-2] == 0xff && encoded[length-1] == 0xd9) {
        rc = 0;
    }
cleanup:
    /* Always stop, including partial startup/capture failure. */
    if (device_service_camera_stop() != AICAM_OK) rc = -EIO;
    if (camera_edgez_power_off() != AICAM_OK) rc = -EIO;
    if (!rc) {
        memcpy(cache, encoded, (size_t)length);
        *out_length = (size_t)length;
    }
    if (encoded) (void)device_service_camera_free_jpeg_buffer(encoded);
    return rc;
}
