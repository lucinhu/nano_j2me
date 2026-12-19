/* These transports are used by the VM worker only. Never restore a state
 * containing a live host socket. Unload joins the worker before cleanup. */
#if NJ_HAVE_POSIX_NETWORK || NJ_HAVE_BLUEZ
static int lr_io_cancelled(void *ud)
{
    nj_lr *s = (nj_lr *)ud;
    lr_mutex_lock(&s->lock);
    int stop = s->stop;
    lr_mutex_unlock(&s->lock);
    return stop;
}
#endif

#if NJ_HAVE_POSIX_NETWORK
static nj_status lr_http_request(void *ud, const char *url, const char *method,
    const char *headers, const nj_u1 *body, nj_u4 body_len, int *status,
    char *rheaders, nj_size rheaders_cap, nj_u1 **out_body, nj_u4 *out_len,
    void *(*alloc_fn)(void *, nj_u4), void *aud)
{
    return nj_posix_http_request(&((nj_lr *)ud)->network, url, method, headers,
        body, body_len, status, rheaders, rheaders_cap, out_body, out_len, alloc_fn, aud);
}

static void *lr_socket_connect(void *ud, const char *url, nj_u4 timeout,
                               nj_socket_info *info, char *err, nj_size cap)
{
    nj_posix_network *net = &((nj_lr *)ud)->network;
    if (!timeout || timeout > net->timeout_ms) timeout = net->timeout_ms;
    return nj_posix_socket_connect(net, url, timeout, info, err, cap);
}

static int lr_socket_read(void *ud, void *h, nj_u1 *buf, int len, nj_u4 timeout)
{
    /* A timeout returns zero, letting the VM observe unload between reads. */
    if (!timeout || timeout > 250) timeout = 250;
    return nj_posix_socket_read(&((nj_lr *)ud)->network, h, buf, len, timeout);
}

static int lr_socket_write(void *ud, void *h, const nj_u1 *buf, int len)
{
    return nj_posix_socket_write(&((nj_lr *)ud)->network, h, buf, len);
}

static int lr_socket_available(void *ud, void *h)
{
    return nj_posix_socket_available(&((nj_lr *)ud)->network, h);
}

static void lr_socket_close(void *ud, void *h)
{
    nj_posix_socket_close(&((nj_lr *)ud)->network, h);
}
#endif

#if NJ_HAVE_BLUEZ
#include "bluez.inc"
#endif

static void lr_transports_init(nj_lr *s)
{
    if (s->deterministic) return;
#if NJ_HAVE_POSIX_NETWORK
    if (!strcmp(lr_option(s, "nano_j2me_network", "disabled"), "enabled")) {
        if (nj_posix_network_init(&s->network) == NJ_OK) {
            s->network.timeout_ms = 4000;
            s->network.cancelled = lr_io_cancelled;
            s->network.cancel_ud = s;
            s->port.http_request = lr_http_request;
            s->port.socket_connect = lr_socket_connect;
            s->port.socket_read = lr_socket_read;
            s->port.socket_write = lr_socket_write;
            s->port.socket_available = lr_socket_available;
            s->port.socket_close = lr_socket_close;
            s->external_io = 1;
            lr_log(s, RETRO_LOG_INFO, "HTTP, HTTPS and TCP enabled");
        } else lr_log(s, RETRO_LOG_WARN, "network backend unavailable");
    }
#endif
#if NJ_HAVE_BLUEZ
    if (!strcmp(lr_option(s, "nano_j2me_bluetooth", "disabled"), "enabled")) {
        if (lr_bluez_init(s)) {
            s->external_io = 1;
            lr_log(s, RETRO_LOG_INFO, "BlueZ RFCOMM client enabled");
        } else lr_log(s, RETRO_LOG_INFO, "no active BlueZ adapter");
    }
#endif
}

static void lr_transports_release(nj_lr *s)
{
#if NJ_HAVE_POSIX_NETWORK
    nj_posix_network_destroy(&s->network);
#endif
#if NJ_HAVE_BLUEZ
    lr_bluez_release(s);
#endif
    s->external_io = 0;
}
