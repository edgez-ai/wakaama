#include "halow_connection.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
static int64_t now=1000;
int64_t edgez_uptime_ms(void) { return now; }
lwm2m_data_t *lwm2m_data_new(int n) { return calloc(n,sizeof(lwm2m_data_t)); }
void lwm2m_data_encode_int(int64_t v,lwm2m_data_t *d) { d->type=LWM2M_TYPE_INTEGER; d->value.asInteger=v; }
int main(void) {
    lwm2m_server_t server={.shortID=1,.lifetime=300,.status=STATE_REGISTERED,.registration=1};
    lwm2m_context_t ctx={.serverList=&server};
    assert(halow_connection_step(&ctx,true)==HALOW_CONN_NONE);
    now+=600000;
    assert(halow_connection_step(&ctx,true)==HALOW_CONN_UPDATE);
    now+=30000;
    assert(halow_connection_step(&ctx,true)==HALOW_CONN_REGISTER);
    server.status=STATE_REG_PENDING; /* runtime rebuilds the old registered context */
    now+=30000;
    assert(halow_connection_step(&ctx,true)==HALOW_CONN_RECONNECT);
    server.status=STATE_REGISTERED;
    server.registration=now/1000;
    assert(halow_connection_step(&ctx,true)==HALOW_CONN_NONE);
    halow_connection_pause(); now+=86400000;
    assert(halow_connection_step(&ctx,false)==HALOW_CONN_NONE);
    assert(halow_connection_wait_ms()==-1);
    halow_connection_wake();
    assert(halow_connection_step(&ctx,true)==HALOW_CONN_REGISTER);
    halow_connection_context_closed();
    server.status=STATE_REGISTERED;
    server.registration=now/1000;
    assert(halow_connection_step(&ctx,true)==HALOW_CONN_NONE);
    halow_connection_pause(); now+=1000; halow_connection_wake();
    assert(halow_connection_step(&ctx,false)==HALOW_CONN_RECONNECT);
    puts("Connection watchdog: probe, staged recovery, WNM pause, expired registration and offline wake passed");
}
