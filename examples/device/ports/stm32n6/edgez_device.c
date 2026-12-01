/* SPDX-License-Identifier: Apache-2.0
 * NE302 ThreadX/lwIP platform for the device-driver camera/sleep objects.
 */
#include "edgez_device.h"
#include "halow_camera.h"
#include "halow_sleep.h"
#include "halow_connection.h"
#include "mm_halow_netif.h"
#include "mem.h"
#include "debug.h"
#include "cmsis_os2.h"
#include "lwip/sockets.h"
#include "lwip/tcpip.h"
#include "lwip/netif.h"
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

extern lwm2m_object_t *get_security_object(int, const char *, char *, char *, uint16_t, bool);
extern lwm2m_object_t *get_server_object(int, const char *, int, bool);
extern void clean_security_object(lwm2m_object_t *);
extern void clean_server_object(lwm2m_object_t *);
static osThreadId_t worker;
static char endpoint[64], address[16];
static volatile bool stop_requested, running;
struct link_session { int fd; };

/* Called only on the LwM2M thread; extend the 32-bit OS tick across wrap. */
int64_t edgez_uptime_ms(void)
{
    static uint32_t previous;
    static uint64_t ticks;
    uint32_t now = osKernelGetTickCount();
    ticks += (uint32_t)(now - previous);
    previous = now;
    return (int64_t)(ticks * 1000 / osKernelGetTickFreq());
}
void *lwm2m_malloc(size_t size) { return hal_mem_alloc(size, MEM_LARGE); }
void lwm2m_free(void *ptr) { halow_camera_free(ptr); }
char *lwm2m_strdup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *p = lwm2m_malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}
int lwm2m_strncmp(const char *a, const char *b, size_t n) { return strncmp(a, b, n); }
int lwm2m_strcasecmp(const char *a, const char *b) { return strcasecmp(a, b); }
time_t lwm2m_gettime(void) { return edgez_uptime_ms() / 1000; }
int lwm2m_seed(void) { return (int)osKernelGetTickCount(); }
void lwm2m_printf(const char *fmt, ...)
{
    va_list args; va_start(args, fmt); vprintf(fmt, args); va_end(args);
}
void *lwm2m_connect_server(uint16_t id, void *data) { (void)id; return data; }
void lwm2m_close_connection(void *session, void *data) { (void)session; (void)data; }
void lwm2m_session_remove(void *session) { (void)session; }
bool lwm2m_session_is_equal(void *a, void *b, void *data) { (void)data; return a == b; }
uint8_t lwm2m_buffer_send(void *session, uint8_t *bytes, size_t size, void *data)
{
    (void)data;
    struct link_session *link = session;
    if (halow_sleep_active()) return COAP_503_SERVICE_UNAVAILABLE;
    return link && link->fd >= 0 && lwip_send(link->fd, bytes, size, 0) == (int)size ?
        COAP_NO_ERROR : COAP_500_INTERNAL_SERVER_ERROR;
}
static uint8_t device_read(lwm2m_context_t *ctx, uint16_t id, int *count,
                           lwm2m_data_t **data, lwm2m_object_t *object)
{
    (void)ctx; (void)object;
    if (id) return COAP_404_NOT_FOUND;
    if (!*count) {
        *data = lwm2m_data_new(4);
        if (!*data) return COAP_500_INTERNAL_SERVER_ERROR;
        *count = 4;
        for (int i = 0; i < 4; ++i) (*data)[i].id = i;
    }
    const char *values[] = {"EdgeZ", "NE302", endpoint, "ne302-device-driver"};
    for (int i = 0; i < *count; ++i) {
        if ((*data)[i].id > 3) return COAP_404_NOT_FOUND;
        lwm2m_data_encode_string(values[(*data)[i].id], &(*data)[i]);
    }
    return COAP_205_CONTENT;
}
static lwm2m_list_t device_instance = {.id = 0};
static lwm2m_object_t device_object = {.objID = 3, .instanceList = &device_instance, .readFunc = device_read};

static int open_link(struct link_session *link)
{
    struct netif *nif = mm_halow_netif_ptr();
    if (!nif || mm_halow_netif_state() != NETIF_STATE_UP) return -ENETDOWN;
    struct sockaddr_in local = {.sin_family = AF_INET};
    struct ifreq iface = {0};
    LOCK_TCPIP_CORE();
    local.sin_addr.s_addr = netif_ip4_addr(nif)->addr;
    netif_index_to_name(netif_get_index(nif), iface.ifr_name);
    UNLOCK_TCPIP_CORE();
    if (!local.sin_addr.s_addr) return -ENETDOWN;
    struct sockaddr_in remote = {.sin_family = AF_INET, .sin_port = PP_HTONS(5683)};
    if (!ip4addr_aton(address, (ip4_addr_t *)&remote.sin_addr)) return -EINVAL;
    int fd = lwip_socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (fd < 0) return -EIO;
    if (lwip_setsockopt(fd, SOL_SOCKET, SO_BINDTODEVICE, &iface, sizeof(iface)) ||
        lwip_bind(fd, (struct sockaddr *)&local, sizeof(local)) ||
        lwip_connect(fd, (struct sockaddr *)&remote, sizeof(remote))) {
        lwip_close(fd); return -EIO;
    }
    link->fd = fd;
    return 0;
}
static void close_context(lwm2m_context_t **ctx, lwm2m_object_t **objects, struct link_session *link)
{
    if (*ctx) lwm2m_close(*ctx);
    *ctx = NULL;
    halow_connection_context_closed();
    halow_sleep_forget_requests();
    if (objects[0]) { clean_security_object(objects[0]); lwm2m_free(objects[0]); objects[0] = NULL; }
    if (objects[1]) { clean_server_object(objects[1]); lwm2m_free(objects[1]); objects[1] = NULL; }
    if (link->fd >= 0) lwip_close(link->fd);
    link->fd = -1;
}
static void run(void *arg)
{
    (void)arg;
    struct link_session link = {.fd = -1};
    lwm2m_context_t *ctx = NULL;
    lwm2m_object_t *objects[] = {NULL, NULL, &device_object, &halow_camera, &halow_sleep, &halow_connection};
    char uri[40];
    snprintf(uri, sizeof(uri), "coap://%s:5683", address);
    if (halow_camera_start()) goto done;
    while (!stop_requested) {
        int sleep_wait = halow_sleep_step(ctx, mm_halow_netif_state() == NETIF_STATE_UP);
        if (halow_sleep_active()) {
            halow_connection_pause();
            uint32_t ticks = (uint32_t)(((uint64_t)(sleep_wait > 0 ? sleep_wait : 1) * osKernelGetTickFreq() + 999) / 1000);
            (void)osThreadFlagsWait(1, osFlagsWaitAny, ticks);
            halow_sleep_step(ctx, mm_halow_netif_state() == NETIF_STATE_UP);
            if (!halow_sleep_active()) halow_connection_wake();
            continue;
        }
        if (!ctx && open_link(&link) == 0) {
            objects[0] = get_security_object(1, uri, NULL, NULL, 0, false);
            objects[1] = get_server_object(1, "U", 300, false);
            ctx = objects[0] && objects[1] ? lwm2m_init(&link) : NULL;
            if (!ctx || lwm2m_configure(ctx, endpoint, NULL, NULL, sizeof(objects)/sizeof(objects[0]), objects)) {
                close_context(&ctx, objects, &link);
            }
        }
        bool online = mm_halow_netif_state() == NETIF_STATE_UP;
        enum halow_connection_action action = halow_connection_step(ctx, online);
        if (action == HALOW_CONN_REGISTER || action == HALOW_CONN_RECONNECT || (!online && ctx)) {
            close_context(&ctx, objects, &link);
            if (action == HALOW_CONN_RECONNECT) {
                (void)mm_halow_netif_ctrl(NETIF_NAME_WIFI_HALOW, NETIF_CMD_DOWN, NULL);
                (void)mm_halow_netif_ctrl(NETIF_NAME_WIFI_HALOW, NETIF_CMD_UP, NULL);
            }
        } else if (action == HALOW_CONN_UPDATE && ctx) {
            (void)lwm2m_update_registration(ctx, 1, false);
        }
        time_t timeout = 1;
        if (ctx && lwm2m_step(ctx, &timeout)) close_context(&ctx, objects, &link);
        if (!ctx) { (void)osThreadFlagsWait(1, osFlagsWaitAny, osKernelGetTickFreq()); continue; }
        fd_set read_set; FD_ZERO(&read_set); FD_SET(link.fd, &read_set);
        struct timeval tv = {.tv_sec = timeout > 0 ? 1 : 0};
        int ready = lwip_select(link.fd + 1, &read_set, NULL, NULL, &tv);
        if (ready > 0) {
            uint8_t packet[1024];
            int n = lwip_recv(link.fd, packet, sizeof(packet), 0);
            if (n > 0) {
                halow_sleep_request_begin(&link, packet, n);
                lwm2m_handle_packet(ctx, packet, n, &link);
                halow_sleep_request_end();
            }
        } else if (ready < 0) close_context(&ctx, objects, &link);
    }
    halow_sleep_cancel();
    close_context(&ctx, objects, &link);
    halow_camera_stop();
done:
    LOG_SVC_INFO("EdgeZ device-driver stopped");
    running = false;
    osThreadExit();
}
int edgez_device_cmd(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "stop")) {
        stop_requested = true;
        if (running && worker) (void)osThreadFlagsSet(worker, 1);
        return 0;
    }
    ip4_addr_t ip;
    if (argc != 4 || strcmp(argv[1], "start") || !ip4addr_aton(argv[2], &ip) ||
        !ip.addr || strlen(argv[2]) >= sizeof(address) || !*argv[3] || strlen(argv[3]) >= sizeof(endpoint)) {
        LOG_SIMPLE("edgez start <server IPv4> <endpoint> | edgez stop\r\n"); return -EINVAL;
    }
    if (running) return -EBUSY;
    strcpy(address, argv[2]); strcpy(endpoint, argv[3]); stop_requested = false;
    const osThreadAttr_t attr = {.name = "EdgeZLwM2M", .stack_size = 16384, .priority = osPriorityBelowNormal};
    running = true;
    worker = osThreadNew(run, NULL, &attr);
    if (!worker) running = false;
    return worker ? 0 : -ENOMEM;
}
