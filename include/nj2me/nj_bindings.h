/*
 * nano_j2me - nj_bindings.h
 *
 * The remappable game actions shared by the desktop client's settings file
 * and ports that implement key rebinding.  These name actions, not host keys:
 * a port maps its own key codes onto these slots, and client.conf stores one
 * portable key name per slot.
 */
#ifndef NJ_BINDINGS_H
#define NJ_BINDINGS_H

#ifdef __cplusplus
extern "C" {
#endif

enum nj_port_bind {
    NJ_PORT_BIND_UP = 0,
    NJ_PORT_BIND_DOWN,
    NJ_PORT_BIND_LEFT,
    NJ_PORT_BIND_RIGHT,
    NJ_PORT_BIND_FIRE,
    NJ_PORT_BIND_SOFT_LEFT,
    NJ_PORT_BIND_SOFT_RIGHT,
    NJ_PORT_BIND_CLEAR,
    NJ_PORT_BIND_GAME_A,
    NJ_PORT_BIND_GAME_B,
    NJ_PORT_BIND_GAME_C,
    NJ_PORT_BIND_GAME_D,
    NJ_PORT_BIND_COUNT
};

#ifdef __cplusplus
}
#endif

#endif /* NJ_BINDINGS_H */
