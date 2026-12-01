#pragma once
#include <stdint.h>
typedef int device_t;
typedef struct { int width, height; } pipe_params_t;
#define DEV_TYPE_VIDEO 0
#define CAM_CMD_GET_PIPE1_PARAM 1
#define CAM_CMD_SET_PIPE1_PARAM 2
#define CAM_CMD_SET_PIPE_CTRL 3
#define CAMERA_CTRL_PIPE1_BIT 2
int camera_edgez_power_on(void);
int camera_edgez_power_off(void);
device_t *device_find_pattern(const char *, int);
int device_ioctl(device_t *, unsigned int, uint8_t *, unsigned long);
