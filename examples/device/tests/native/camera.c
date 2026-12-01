#include "halow_camera.h"
#include "device_service.h"
#include "camera.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static bool powered, pending;
static int stops, fail_capture, fail_start, fail_stop, output_length = 6;
static uint8_t output[512*1024+1] = {0xff,0xd8,1,2,0xff,0xd9};
static device_t device;
static pipe_params_t params;
void *hal_mem_alloc(size_t n, int type) { (void)type; return calloc(1,n); }
void hal_mem_free(void *p) { free(p); }
bool halow_sleep_pending(void) { return pending; }
bool halow_sleep_active(void) { return false; }
int camera_edgez_power_on(void) { assert(!powered); powered = true; return 0; }
int camera_edgez_power_off(void) { powered = false; ++stops; return 0; }
int device_service_camera_init(void) { return 0; }
int device_service_camera_start(void) { assert(powered); return fail_start; }
int device_service_camera_stop(void) { assert(powered); return fail_stop; }
int device_service_camera_capture(uint8_t **p, int *n, int ai, void *result, void *id) {
    (void)ai; (void)result; (void)id; assert(powered);
    *p = output; *n = output_length; return fail_capture;
}
int device_service_camera_free_jpeg_buffer(uint8_t *p) { assert(p == output); return 0; }
device_t *device_find_pattern(const char *s, int type) { (void)s; (void)type; return &device; }
int device_ioctl(device_t *d, unsigned int cmd, uint8_t *p, unsigned long n) {
    (void)n; assert(d == &device && powered);
    if (cmd == CAM_CMD_GET_PIPE1_PARAM) memset(p,0,sizeof(params));
    if (cmd == CAM_CMD_SET_PIPE1_PARAM) memcpy(&params,p,sizeof(params));
    return 0;
}
lwm2m_data_t *lwm2m_data_new(int n) { return calloc(n,sizeof(lwm2m_data_t)); }
void lwm2m_data_encode_int(int64_t v,lwm2m_data_t *d) { d->type=LWM2M_TYPE_INTEGER; d->value.asInteger=v; }
void lwm2m_data_encode_string(const char *s,lwm2m_data_t *d) { (void)s; d->type=LWM2M_TYPE_STRING; }
int lwm2m_stringToUri(const char *s, size_t n, lwm2m_uri_t *uri) { (void)s; (void)n; memset(uri,0,sizeof(*uri)); return 1; }
void lwm2m_resource_value_changed(lwm2m_context_t *ctx,lwm2m_uri_t *uri) { (void)ctx; (void)uri; }
int __real_lwm2m_data_serialize(lwm2m_uri_t *uri,int n,lwm2m_data_t *d,lwm2m_media_type_t *f,uint8_t **p) {
    (void)uri;(void)n;(void)d;(void)f;(void)p;return -1;
}
extern int __wrap_lwm2m_data_serialize(lwm2m_uri_t *,int,lwm2m_data_t *,lwm2m_media_type_t *,uint8_t **);
static int execute(lwm2m_context_t *ctx) { return halow_camera.executeFunc(ctx,0,0,NULL,0,&halow_camera); }
int main(void) {
    lwm2m_context_t ctx={0};
    assert(!halow_camera_start());
    assert(execute(&ctx)==COAP_204_CHANGED && !powered && stops==1);
    assert(params.width==640 && params.height==480);
    int n=1; lwm2m_data_t *d=lwm2m_data_new(1); d->id=1;
    assert(halow_camera.readFunc(&ctx,0,&n,&d,&halow_camera)==COAP_205_CONTENT);
    assert(d->value.asBuffer.length==6 && !memcmp(d->value.asBuffer.buffer,output,6));
    uint8_t *p=NULL; lwm2m_media_type_t format=LWM2M_CONTENT_OPAQUE;
    assert(__wrap_lwm2m_data_serialize(NULL,1,d,&format,&p)==6 && p==d->value.asBuffer.buffer);
    halow_camera_free(p); /* borrowed cache must survive Wakaama cleanup */
    format=LWM2M_CONTENT_TLV;
    assert(__wrap_lwm2m_data_serialize(NULL,1,d,&format,&p)==10 && p[0]==0xd0 && p[3]==6);
    halow_camera_free(p);
    fail_capture=1; assert(execute(&ctx)==COAP_500_INTERNAL_SERVER_ERROR && !powered && stops==2);
    assert(d->value.asBuffer.length==6); fail_capture=0;
    output[2]=9; fail_stop=1;
    assert(execute(&ctx)==COAP_500_INTERNAL_SERVER_ERROR && !powered);
    assert(d->value.asBuffer.buffer[2]==1); /* cleanup failure must retain prior image */
    output[2]=1; fail_stop=0;
    pending=true; assert(execute(&ctx)==COAP_503_SERVICE_UNAVAILABLE && !powered); pending=false;
    fail_start=1; assert(execute(&ctx)==COAP_500_INTERNAL_SERVER_ERROR && !powered); fail_start=0;
    output_length=sizeof(output); assert(execute(&ctx)==COAP_500_INTERNAL_SERVER_ERROR && !powered);
    output_length=70000; output[69998]=0xff;output[69999]=0xd9;
    assert(execute(&ctx)==COAP_204_CHANGED && !powered);
    assert(halow_camera.readFunc(&ctx,0,&n,&d,&halow_camera)==COAP_205_CONTENT);
    format=LWM2M_CONTENT_TLV;
    assert(__wrap_lwm2m_data_serialize(NULL,1,d,&format,&p)==70005);
    assert(p[0]==0xd8 && p[2]==1 && p[3]==0x11 && p[4]==0x70);
    halow_camera_free(p); free(d); halow_camera_stop();
    puts("Camera object: capture, resolution, retained JPEG, Block2/TLV borrowing, error cleanup, WNM exclusion passed");
}
