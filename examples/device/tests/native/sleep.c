/* Exercise the actual ported WNM object with a fake AP and monotonic clock. */
#include "halow_sleep.h"
#include <assert.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static int64_t now = 1000;
static int enters, exits, enter_result, exit_result;
static bool gated;
int64_t edgez_uptime_ms(void) { return now; }
int halow_wnm_enter(void) {
    ++enters; now += 20; gated = !enter_result; return enter_result;
}
int halow_wnm_exit(void) { ++exits; now += 20; gated = false; return exit_result; }
lwm2m_data_t *lwm2m_data_new(int n) { return calloc(n, sizeof(lwm2m_data_t)); }
void lwm2m_data_encode_int(int64_t v, lwm2m_data_t *d) { d->type = LWM2M_TYPE_INTEGER; d->value.asInteger = v; }
int lwm2m_data_decode_int(const lwm2m_data_t *d, int64_t *v) {
    if (d->type != LWM2M_TYPE_INTEGER) return 0;
    *v = d->value.asInteger; return 1;
}
void lwm2m_resource_value_changed(lwm2m_context_t *ctx, lwm2m_uri_t *uri) {
    assert(ctx && !gated && uri->objectId == 31026 && uri->resourceId < 12);
}
static int write_duration(lwm2m_context_t *ctx, int64_t v) {
    lwm2m_data_t d = {.id = 1}; lwm2m_data_encode_int(v, &d);
    return halow_sleep.writeFunc(ctx, 0, 1, &d, &halow_sleep, LWM2M_WRITE_REPLACE_RESOURCES);
}
static int execute(lwm2m_context_t *ctx) { return halow_sleep.executeFunc(ctx, 0, 0, NULL, 0, &halow_sleep); }
static int64_t read_value(lwm2m_context_t *ctx, uint16_t rid) {
    int n = 1; lwm2m_data_t *d = lwm2m_data_new(1); d->id = rid;
    assert(halow_sleep.readFunc(ctx, 0, &n, &d, &halow_sleep) == COAP_205_CONTENT);
    int64_t v = d->value.asInteger; free(d); return v;
}
int main(void) {
    lwm2m_context_t ctx = {0};
    assert(write_duration(&ctx, 0) == COAP_400_BAD_REQUEST);
    assert(write_duration(&ctx, 86401) == COAP_400_BAD_REQUEST);
    assert(write_duration(&ctx, 86400) == COAP_204_CHANGED);
    assert(write_duration(&ctx, 10) == COAP_204_CHANGED);
    assert(execute(&ctx) == COAP_204_CHANGED && enters == 0);
    assert(execute(&ctx) == COAP_503_SERVICE_UNAVAILABLE);
    assert(write_duration(&ctx, 20) == COAP_503_SERVICE_UNAVAILABLE);
    assert(halow_sleep_step(&ctx, true) == 2000);
    now += 1999; assert(halow_sleep_step(&ctx, true) == 1 && enters == 0);
    lwm2m_transaction_t tx = {0}; ctx.transactionList = &tx;
    ++now; assert(halow_sleep_step(&ctx, true) == 100 && enters == 0);
    ctx.transactionList = NULL;
    assert(halow_sleep_step(&ctx, true) == 10000 && gated);
    now += 9999; assert(halow_sleep_step(&ctx, false) == 1 && exits == 0);
    ++now; assert(halow_sleep_step(&ctx, true) == -1 && !gated && exits == 1);
    assert(read_value(&ctx, 4) == 1 && read_value(&ctx, 5) == 20 && read_value(&ctx, 7) == 10000);
    enter_result = 13;
    assert(execute(&ctx) == COAP_204_CHANGED); now += 2000;
    assert(halow_sleep_step(&ctx, true) == -1 && !gated && read_value(&ctx, 3) == 13);
    enter_result = 0;
    assert(execute(&ctx) == COAP_204_CHANGED); ctx.transactionList = &tx; now += 12000;
    assert(halow_sleep_step(&ctx, true) == -1 && read_value(&ctx, 3) == -EBUSY);
    assert(ctx.transactionList == &tx); ctx.transactionList = NULL;
    exit_result = 6;
    assert(execute(&ctx) == COAP_204_CHANGED); now += 2000;
    assert(halow_sleep_step(&ctx, true) == 10000); now += 10000;
    assert(halow_sleep_step(&ctx, true) == -1 && !gated && read_value(&ctx, 3) == 6);
    exit_result = 0;
    uint8_t packet[] = {0x41, 2, 0x12, 0x34, 0x77};
    halow_sleep_request_begin(&ctx, packet, sizeof(packet));
    assert(execute(&ctx) == COAP_204_CHANGED);
    assert(execute(&ctx) == COAP_204_CHANGED); halow_sleep_request_end();
    now += 2000; assert(halow_sleep_step(&ctx, true) == 10000);
    now += 10000; halow_sleep_step(&ctx, true);
    int prior = enters;
    halow_sleep_request_begin(&ctx, packet, sizeof(packet));
    assert(execute(&ctx) == COAP_204_CHANGED && !halow_sleep_pending() && enters == prior);
    halow_sleep_request_end();
    assert(execute(&ctx) == COAP_204_CHANGED); now += 2000;
    assert(halow_sleep_step(&ctx, true) == 10000 && gated);
    halow_sleep_cancel(); assert(!gated && !halow_sleep_active());
    assert(execute(&ctx) == COAP_204_CHANGED);
    assert(halow_sleep_step(&ctx, false) == -1 && read_value(&ctx, 3) == -ENETDOWN);
    puts("WNM object: duration, deferred entry, TX drain, AP rejection, timer, exit error, dedup, cancellation passed");
}
