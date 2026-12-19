/* Exercise the actual Linux stream callbacks without radio traffic. */
#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "nj2me/nj.h"

#define LR_BT_SLOTS 8
typedef struct { int adapter, fd[LR_BT_SLOTS]; } lr_bluez;
typedef struct { lr_bluez radio; nj_port port; int stop; } nj_lr;
static int lr_io_cancelled(void *ud) { return ((nj_lr *)ud)->stop; }
static uint64_t lr_real_ms(void) { return 100; }
static int lr_hex_digit(int c)
{
    const char *digits = "0123456789ABCDEFabcdef";
    const char *p = c ? strchr(digits, c) : NULL;
    if (!p) return -1;
    return (int)(p - digits) - (p - digits >= 16 ? 6 : 0);
}
#include "../src/port/libretro/bluez.inc"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "failed line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void)
{
    struct sockaddr_rc peer;
    struct bt_security security;
    char addr[18];
    const char *invalid[] = {
        "btspp://", "btspp://1", "btspp://localhost:1101", "btl2cap://001122334455:3",
        "btspp://001122334455:0", "btspp://001122334455:31", "btspp://001122334455:1x",
        "btspp://001122334455:22;encrypt=unknown", "btspp://001122334455:3;master=true"
    };
    (void)lr_bluez_init;
    for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; ++i)
        CHECK(!lr_bt_endpoint(invalid[i], &peer, &security));
    CHECK(lr_bt_endpoint("btspp://01ab23CD4506:30;authenticate=true;encrypt=true;master=false",
                         &peer, &security));
    lr_bt_address(addr, &peer.rc_bdaddr);
    CHECK(!strcmp(addr, "01AB23CD4506") && peer.rc_channel == 30);
    CHECK(security.level == BT_SECURITY_HIGH);
    nj_lr s = {0};
    int pair[2];
    CHECK(socketpair(AF_UNIX, SOCK_STREAM, 0, pair) == 0);
    for (int i = 0; i < LR_BT_SLOTS; ++i) s.radio.fd[i] = -1;
    s.radio.fd[0] = pair[0];
    s.port.bt_local = lr_bt_local;
    void *handle = (void *)(uintptr_t)1;
    nj_u1 data[3] = {1, 2, 3};
    CHECK(lr_bt_read(&s, handle, data, 3, 1) == 0);
    CHECK(lr_bt_write(&s, handle, data, 3) == 3);
    CHECK(read(pair[1], data, 3) == 3 && data[1] == 2);
    data[0] = 42;
    CHECK(write(pair[1], data, 1) == 1);
    CHECK(lr_bt_read(&s, handle, data, 3, 10) == 1 && data[0] == 42);
    CHECK(lr_bt_read(&s, NULL, data, 1, 1) < 0);
    s.stop = 1;
    CHECK(lr_bt_read(&s, handle, data, 3, 100) < 0);
    CHECK(lr_bt_write(&s, handle, data, 3) < 0);
    lr_bluez_release(&s);
    CHECK(lr_bt_write(&s, handle, data, 3) < 0);
    CHECK(read(pair[1], data, 1) == 0);
    close(pair[1]);
    puts("PASS BlueZ RFCOMM endpoint, local stream, timeout and teardown");
    return 0;
}
