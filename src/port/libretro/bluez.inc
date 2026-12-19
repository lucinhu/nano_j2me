/* Linux Classic Bluetooth. Expose an active adapter and existing ACL peers
 * without starting an inquiry, pairing, or changing discoverability. */
#include <errno.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <bluetooth/bluetooth.h>
#include <bluetooth/hci.h>
#include <bluetooth/hci_lib.h>
#include <bluetooth/rfcomm.h>

static void lr_bt_address(char *out, const bdaddr_t *addr)
{
    for (unsigned i = 0; i < 6; ++i)
        snprintf(out + 2 * i, 3, "%02X", (unsigned)addr->b[5 - i]);
}

static nj_status lr_bt_local(void *ud, nj_bt_local *out)
{
    struct hci_dev_info dev;
    int id = ((nj_lr *)ud)->radio.adapter;
    if (!out || hci_devinfo(id, &dev) || !(dev.flags & (1u << HCI_UP)))
        return NJ_ERR_UNSUPPORTED;
    memset(out, 0, sizeof *out);
    lr_bt_address(out->address, &dev.bdaddr);
    snprintf(out->name, sizeof out->name, "%.*s", (int)sizeof dev.name, dev.name);
    out->discoverable = (dev.flags & (1u << HCI_ISCAN)) ? 0x9e8b33 : 0x9e8b00;
    out->inquiry_ms = 300;
    return NJ_OK;
}

static int lr_bt_peers(void *ud, nj_bt_device *out, int max, nj_u4 duration_ms)
{
    int id = ((nj_lr *)ud)->radio.adapter, count = 0;
    (void)duration_ms;
    if (max < 1 || !out) return 0;
    if (max > 32) max = 32;
    struct hci_conn_list_req *list = calloc(1, sizeof *list + (size_t)max * sizeof list->conn_info[0]);
    if (!list) return -1;
    list->dev_id = (uint16_t)id;
    list->conn_num = (uint16_t)max;
    int fd = hci_open_dev(id);
    if (fd < 0 || ioctl(fd, HCIGETCONNLIST, list) < 0) count = -1;
    else for (int i = 0; i < list->conn_num && i < max; ++i) {
        if (list->conn_info[i].type != ACL_LINK) continue;
        memset(&out[count], 0, sizeof out[count]);
        lr_bt_address(out[count++].address, &list->conn_info[i].bdaddr);
    }
    if (fd >= 0) hci_close_dev(fd);
    free(list);
    return count;
}

/* Only direct RFCOMM channels. An SDP UUID or an L2CAP PSM is not a channel. */
static int lr_bt_endpoint(const char *url, struct sockaddr_rc *peer, struct bt_security *security)
{
    if (!url || strncmp(url, "btspp://", 8)) return 0;
    const char *p = url + 8;
    memset(peer, 0, sizeof *peer);
    peer->rc_family = AF_BLUETOOTH;
    for (int i = 5; i >= 0; --i) {
        int hi = lr_hex_digit(*p++);
        if (hi < 0) return 0;
        int lo = lr_hex_digit(*p++);
        if (lo < 0) return 0;
        peer->rc_bdaddr.b[i] = (uint8_t)(hi * 16 + lo);
    }
    if (*p++ != ':' || *p < '0' || *p > '9') return 0;
    int channel = *p++ - '0';
    if (*p >= '0' && *p <= '9') channel = channel * 10 + *p++ - '0';
    if (channel < 1 || channel > 30) return 0;
    peer->rc_channel = (uint8_t)channel;
    memset(security, 0, sizeof *security);
    security->level = BT_SECURITY_MEDIUM;
    while (*p) {
        if (*p++ != ';') return 0;
        int master = !strncmp(p, "master=", 7);
        if (master) p += 7;
        else if (!strncmp(p, "authenticate=", 13)) p += 13;
        else if (!strncmp(p, "encrypt=", 8)) p += 8;
        else return 0;
        if (!strncmp(p, "false", 5)) p += 5;
        else if (!master && !strncmp(p, "true", 4)) {
            security->level = BT_SECURITY_HIGH;
            p += 4;
        } else return 0;
    }
    return 1;
}

/* Never interpret an arbitrary handle from the Java heap as a host fd. */
static int *lr_bt_slot(nj_lr *s, void *handle)
{
    uintptr_t index = (uintptr_t)handle - 1;
    return index < LR_BT_SLOTS && s->radio.fd[index] >= 0 ? &s->radio.fd[index] : NULL;
}

static int lr_bt_wait(void *ud, int fd, short events, nj_u4 ms)
{
    struct pollfd p = {fd, events, 0};
    do {
        if (lr_io_cancelled(ud)) return -1;
        nj_u4 slice = ms > 50 ? 50 : ms;
        int rc = poll(&p, 1, (int)slice);
        if (rc < 0) return -1;
        if (rc) return (p.revents & events) ? 1 : -1;
        ms -= slice;
    } while (ms);
    return 0;
}

static void *lr_bt_connect(void *ud, const char *url, nj_u4 timeout, char *err, nj_size cap)
{
    nj_lr *s = (nj_lr *)ud;
    struct sockaddr_rc peer;
    struct bt_security security;
    unsigned slot = 0;
    while (slot < LR_BT_SLOTS && s->radio.fd[slot] >= 0) ++slot;
    if (lr_io_cancelled(ud) || slot == LR_BT_SLOTS || !lr_bt_endpoint(url, &peer, &security)) {
        if (err && cap) snprintf(err, cap, "expected an available RFCOMM channel (1-30)");
        return NULL;
    }
    int fd = socket(AF_BLUETOOTH, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, BTPROTO_RFCOMM);
    if (fd < 0 || setsockopt(fd, SOL_BLUETOOTH, BT_SECURITY, &security, sizeof security)) goto fail;
    if (connect(fd, (struct sockaddr *)&peer, sizeof peer)) {
        int error = 0;
        socklen_t size = sizeof error;
        if (errno != EINPROGRESS ||
            lr_bt_wait(ud, fd, POLLOUT, timeout && timeout < 4000 ? timeout : 4000) != 1 ||
            getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) || error) goto fail;
    }
    s->radio.fd[slot] = fd;
    return (void *)(uintptr_t)(slot + 1);
fail:
    if (fd >= 0) close(fd);
    if (err && cap) snprintf(err, cap, "BlueZ RFCOMM connection failed");
    return NULL;
}

static int lr_bt_read(void *ud, void *handle, nj_u1 *data, int len, nj_u4 timeout)
{
    int *fd = lr_bt_slot(ud, handle);
    if (!fd || !data || len < 0) return -1;
    if (!len) return 0;
    int ready = lr_bt_wait(ud, *fd, POLLIN, timeout && timeout < 250 ? timeout : 250);
    if (ready <= 0) return ready;
    ssize_t n = recv(*fd, data, (size_t)len, 0);
    return n > 0 ? (int)n : -1;
}

static int lr_bt_write(void *ud, void *handle, const nj_u1 *data, int len)
{
    int *fd = lr_bt_slot(ud, handle);
    if (!fd || !data || len < 0) return -1;
    int sent = 0;
    uint64_t deadline = lr_real_ms() + 4000;
    while (sent < len) {
        uint64_t now = lr_real_ms();
        if (now >= deadline || lr_bt_wait(ud, *fd, POLLOUT, (nj_u4)(deadline - now)) != 1) return -1;
        ssize_t n = send(*fd, data + sent, (size_t)(len - sent), MSG_NOSIGNAL);
        if (n <= 0) return -1;
        sent += (int)n;
    }
    return sent;
}

static void lr_bt_close(void *ud, void *handle)
{
    int *fd = lr_bt_slot(ud, handle);
    if (fd) {
        close(*fd);
        *fd = -1;
    }
}

static int lr_bluez_init(nj_lr *s)
{
    nj_bt_local local;
    s->radio.adapter = hci_get_route(NULL);
    if (s->radio.adapter < 0 || lr_bt_local(s, &local) != NJ_OK) return 0;
    for (unsigned i = 0; i < LR_BT_SLOTS; ++i) s->radio.fd[i] = -1;
    s->port.bt_local = lr_bt_local;
    s->port.bt_inquiry = lr_bt_peers;
    s->port.bt_connect = lr_bt_connect;
    s->port.bt_read = lr_bt_read;
    s->port.bt_write = lr_bt_write;
    s->port.bt_close = lr_bt_close;
    return 1;
}

static void lr_bluez_release(nj_lr *s)
{
    if (!s->port.bt_local) return;
    for (unsigned i = 0; i < LR_BT_SLOTS; ++i)
        lr_bt_close(s, (void *)(uintptr_t)(i + 1));
    s->port.bt_local = NULL;
}
