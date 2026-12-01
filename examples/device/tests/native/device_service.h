#pragma once
#include <stdint.h>
#include <stddef.h>
#define AICAM_OK 0
#define AICAM_ERROR_BUSY (-3)
#define AICAM_FALSE 0
int device_service_camera_init(void);
int device_service_camera_start(void);
int device_service_camera_stop(void);
int device_service_camera_capture(uint8_t **, int *, int, void *, void *);
int device_service_camera_free_jpeg_buffer(uint8_t *);
