/* SPDX-License-Identifier: Apache-2.0
 * Shared camera object 5001 adapted from edgez-ai/device-driver.
 */
#include "halow_camera.h"
#include "halow_sleep.h"
#include "device_port.h"
#include <errno.h>
#include <string.h>
#define ARRAY_SIZE(a) (sizeof(a)/sizeof((a)[0]))
#define CAPTURE 0
#define IMAGE 1
#define IMAGE_LENGTH 2
#define RESOLUTION 3
#define BUFFER_SIZE 5
#ifndef EDGEZ_CAMERA_CAPACITY
#define EDGEZ_CAMERA_CAPACITY (512U * 1024U)
#endif
#define JPEG_CAPACITY EDGEZ_CAMERA_CAPACITY
#define JPEG_TLV_HEADER_SHORT 4U
#define JPEG_TLV_HEADER_MAX 5U
static uint8_t *jpeg_storage, *jpeg;
static size_t jpeg_length, camera_size;
static const struct { const char *name; uint16_t width, height; } camera_sizes[] = {
    {"640x480", 640, 480}, {"320x240", 320, 240}, {"160x120", 160, 120},
    {"800x600", 800, 600}, {"1024x768", 1024, 768}, {"1024x720", 1024, 720}, {"1280x720", 1280, 720},
};
int halow_camera_start(void)
{
    if (jpeg_storage) return 0;
    jpeg_storage = edgez_camera_alloc(JPEG_CAPACITY + JPEG_TLV_HEADER_MAX);
    if (!jpeg_storage) return -ENOMEM;
    jpeg = jpeg_storage + JPEG_TLV_HEADER_MAX;
    return 0;
}
void halow_camera_stop(void)
{
    edgez_camera_release(jpeg_storage);
    jpeg_storage = jpeg = NULL;
    jpeg_length = 0;
}
static int camera_capture_powered(void)
{
    if (halow_sleep_pending() || halow_sleep_active()) return -EAGAIN;
    if (!jpeg) return -ENODEV;
    return edgez_camera_capture(camera_sizes[camera_size].width,
        camera_sizes[camera_size].height, jpeg, JPEG_CAPACITY, &jpeg_length);
}
static uint8_t camera_read(lwm2m_context_t *ctx, uint16_t id, int *size,
			   lwm2m_data_t **data, lwm2m_object_t *object)
{
	if (id != 0) return COAP_404_NOT_FOUND;
	if (*size == 0) {
		*data = lwm2m_data_new(3);
		if (*data == NULL) return COAP_500_INTERNAL_SERVER_ERROR;
		*size = 3;
		(*data)[0].id = IMAGE_LENGTH;
		(*data)[1].id = RESOLUTION;
		(*data)[2].id = BUFFER_SIZE;
	}
	for (int i = 0; i < *size; ++i) {
		lwm2m_data_t *entry = &(*data)[i];

		switch (entry->id) {
		case IMAGE:
			if (!jpeg_length) return COAP_404_NOT_FOUND;
			entry->type = LWM2M_TYPE_OPAQUE;
			entry->value.asBuffer.buffer = jpeg;
			entry->value.asBuffer.length = jpeg_length;
			break;
		case IMAGE_LENGTH:
			lwm2m_data_encode_int(jpeg_length, entry);
			break;
		case RESOLUTION:
			lwm2m_data_encode_string(camera_sizes[camera_size].name, entry);
			break;
		case BUFFER_SIZE:
			lwm2m_data_encode_int(JPEG_CAPACITY, entry);
			break;
		default:
			return COAP_404_NOT_FOUND;
		}
	}
	return COAP_205_CONTENT;
}

static uint8_t camera_discover(lwm2m_context_t *ctx, uint16_t id, int *size,
			       lwm2m_data_t **data, lwm2m_object_t *object)
{
	static const uint16_t resources[] = {CAPTURE, IMAGE, IMAGE_LENGTH, RESOLUTION, BUFFER_SIZE};

	if (id != 0) return COAP_404_NOT_FOUND;
	if (*size == 0) {
		*data = lwm2m_data_new(ARRAY_SIZE(resources));
		if (*data == NULL) return COAP_500_INTERNAL_SERVER_ERROR;
		*size = ARRAY_SIZE(resources);
		for (int i = 0; i < *size; ++i) (*data)[i].id = resources[i];
	}
	return COAP_205_CONTENT;
}

static uint8_t camera_write(lwm2m_context_t *ctx, uint16_t id, int count,
			    lwm2m_data_t *data, lwm2m_object_t *object,
			    lwm2m_write_type_t type)
{
	if (id != 0) return COAP_404_NOT_FOUND;
	if (count != 1 || data[0].id != RESOLUTION) return COAP_405_METHOD_NOT_ALLOWED;
	if (data[0].type != LWM2M_TYPE_STRING && data[0].type != LWM2M_TYPE_OPAQUE) {
		return COAP_400_BAD_REQUEST;
	}
	const uint8_t *value = data[0].value.asBuffer.buffer;

	for (size_t i = 0; i < ARRAY_SIZE(camera_sizes); ++i) {
		size_t length = strlen(camera_sizes[i].name);

		if (data[0].value.asBuffer.length == length &&
		    memcmp(value, camera_sizes[i].name, length) == 0) {
			camera_size = i;
			return COAP_204_CHANGED;
		}
	}
	return COAP_400_BAD_REQUEST;
}

static void camera_notify(lwm2m_context_t *ctx, const char *path)
{
	lwm2m_uri_t uri;

	lwm2m_stringToUri(path, strlen(path), &uri);
	lwm2m_resource_value_changed(ctx, &uri);
}

static uint8_t camera_execute(lwm2m_context_t *ctx, uint16_t id, uint16_t resource,
			      uint8_t *args, int length, lwm2m_object_t *object)
{
	if (id != 0) return COAP_404_NOT_FOUND;
	if (resource != CAPTURE) return COAP_405_METHOD_NOT_ALLOWED;
	if (length != 0) return COAP_400_BAD_REQUEST;
	int rc = camera_capture_powered();

	if (rc != 0) {
		if (rc == -EAGAIN) return COAP_503_SERVICE_UNAVAILABLE;
		return COAP_500_INTERNAL_SERVER_ERROR;
	}
	camera_notify(ctx, "/5001/0/2");
	return COAP_204_CHANGED;
}

static lwm2m_list_t camera_instance = {.id = 0};
lwm2m_object_t halow_camera = {
	.objID = 5001,
	.instanceList = &camera_instance,
	.readFunc = camera_read,
	.discoverFunc = camera_discover,
	.writeFunc = camera_write,
	.executeFunc = camera_execute,
};

/* Wakaama's Block2 responder serializes the resource on each request.
 * Lend it the stable JPEG for opaque and TLV responses instead of copying it.
 * Both the data node and the outgoing payload release through lwm2m_free.
 */
void halow_camera_free(void *value)
{
	if (!jpeg || (value != jpeg && value != jpeg - JPEG_TLV_HEADER_SHORT && value != jpeg_storage)) {
		edgez_camera_release(value);
	}
}

int __real_lwm2m_data_serialize(lwm2m_uri_t *uri, int size, lwm2m_data_t *data,
				lwm2m_media_type_t *format, uint8_t **buffer);

int __wrap_lwm2m_data_serialize(lwm2m_uri_t *uri, int size, lwm2m_data_t *data,
				lwm2m_media_type_t *format, uint8_t **buffer)
{
	if (jpeg && size == 1 && data->type == LWM2M_TYPE_OPAQUE &&
	    data->value.asBuffer.buffer == jpeg) {
		if (*format == LWM2M_CONTENT_OPAQUE) {
			*buffer = jpeg;
			return jpeg_length;
		}
		if (*format == LWM2M_CONTENT_TLV) {
			/* Preserve the 16-bit TLV header for JPEGs smaller than 64 KiB. */
			bool long_length = jpeg_length > UINT16_MAX;
			size_t header_length = long_length ? JPEG_TLV_HEADER_MAX : JPEG_TLV_HEADER_SHORT;
			uint8_t *header = jpeg - header_length;

			header[0] = long_length ? 0xd8 : 0xd0;
			header[1] = IMAGE;
			if (long_length) {
				header[2] = jpeg_length >> 16; header[3] = jpeg_length >> 8; header[4] = jpeg_length;
			} else {
				header[2] = jpeg_length >> 8; header[3] = jpeg_length;
			}
			*buffer = header;
			return jpeg_length + header_length;
		}
	}
	return __real_lwm2m_data_serialize(uri, size, data, format, buffer);
}
