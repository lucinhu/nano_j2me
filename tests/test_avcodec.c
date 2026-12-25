/*
 * nano_j2me - tests/test_avcodec.c
 *
 * Tests for the nj_avcodec seam: the built-in providers, and the promise that
 * a port can replace one at run time.  A game does not care which decoder runs,
 * but a port with a hardware codec does - and the seam is only real if the
 * replacement path is tested, not just the lookup.
 *
 * The MP3 bytes below are 0.4 s of 440 Hz sine, 22.05 kHz mono at 24 kbit/s,
 * encoded by ffmpeg.  It is here so createPlayer() takes the same path a game's
 * asset would.
 *
 * Usage: test_avcodec
 */
#include "nj2me/nj.h"
#include "nj2me/nj_port_headless.h"
#include "nj2me/nj_avcodec.h"
#include "nj_internal.h"
#include "nj_midp.h"
#include "m4v_clip.h"
#include "m4v_audio_clip.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks;
static int fails;

static void ok(int cond, const char *what)
{
    checks++;
    if (!cond) {
        fails++;
        fprintf(stderr, "FAIL: %s\n", what);
    }
}

#define MEDIA_MGR "javax/microedition/media/Manager"

static const nj_u1 mp3[] = {
    0xffu, 0xf3u, 0x30u, 0xc4u, 0x00u, 0x0eu, 0x20u, 0x46u, 0xa4u, 0x5fu, 0x49u, 0x18u,
    0x02u, 0x0au, 0xe5u, 0xb6u, 0xdau, 0x00u, 0x46u, 0x8du, 0x1au, 0x34u, 0x6du, 0xecu,
    0x20u, 0x8cu, 0x56u, 0x09u, 0x80u, 0x70u, 0x36u, 0x1bu, 0x27u, 0x6cu, 0x1cu, 0x50u,
    0x20u, 0xe8u, 0x3eu, 0x0fu, 0x83u, 0xe7u, 0xf2u, 0x81u, 0x8cu, 0xb8u, 0x3fu, 0xcau,
    0x3au, 0x73u, 0x82u, 0x6fu, 0xcbu, 0x82u, 0x1au, 0x81u, 0x33u, 0xf8u, 0x9cu, 0x10u,
    0xd4u, 0x09u, 0x9fu, 0xc9u, 0x82u, 0x1cu, 0x06u, 0xfeu, 0xeeu, 0x95u, 0x46u, 0xe2u,
    0xd1u, 0x69u, 0x59u, 0x7bu, 0x00u, 0x98u, 0xffu, 0xf3u, 0x32u, 0xc4u, 0x08u, 0x10u,
    0x08u, 0xd6u, 0x80u, 0x01u, 0x9cu, 0x80u, 0x00u, 0x9cu, 0x50u, 0x60u, 0x66u, 0xcbu,
    0x58u, 0x32u, 0x10u, 0x90u, 0xa0u, 0x18u, 0x62u, 0x08u, 0x61u, 0xa1u, 0xc0u, 0xc6u,
    0x07u, 0x03u, 0x0bu, 0x4du, 0x96u, 0xe1u, 0x8fu, 0x41u, 0x4eu, 0xc8u, 0x8eu, 0x44u,
    0xa2u, 0x21u, 0x5fu, 0xc8u, 0x70u, 0xe7u, 0x0eu, 0x77u, 0xe6u, 0x24u, 0xe9u, 0x32u,
    0x65u, 0xfeu, 0x5eu, 0x2fu, 0x22u, 0x89u, 0x8fu, 0xc4u, 0x41u, 0x50u, 0x55u, 0x9fu,
    0x96u, 0x3cu, 0x0au, 0xaau, 0xc6u, 0x85u, 0x9cu, 0xbbu, 0x24u, 0x00u, 0x03u, 0x18u,
    0x05u, 0xffu, 0xf3u, 0x30u, 0xc4u, 0x09u, 0x10u, 0xc0u, 0x5au, 0x28u, 0x01u, 0xdfu,
    0x00u, 0x00u, 0xe0u, 0x1cu, 0x18u, 0x07u, 0x20u, 0xbau, 0x18u, 0x10u, 0x20u, 0x8cu,
    0x18u, 0x24u, 0xa0u, 0x34u, 0x18u, 0x1au, 0xe1u, 0x16u, 0x18u, 0x65u, 0x21u, 0x56u,
    0x1au, 0x43u, 0x63u, 0x56u, 0x98u, 0x69u, 0x41u, 0x3eu, 0x91u, 0x04u, 0x28u, 0x60u,
    0x0du, 0x80u, 0x24u, 0x60u, 0x1fu, 0x80u, 0x98u, 0x0au, 0x00u, 0xecu, 0xc0u, 0x0cu,
    0x00u, 0x1cu, 0xb6u, 0x4cu, 0x0du, 0x7au, 0xe3u, 0xffu, 0xffu, 0xc9u, 0x7fu, 0xeau,
    0xffu, 0xdeu, 0xaeu, 0xb4u, 0x63u, 0x01u, 0x50u, 0xffu, 0xf3u, 0x32u, 0xc4u, 0x07u,
    0x0du, 0x78u, 0xfeu, 0x18u, 0x00u, 0xfeu, 0xc4u, 0x64u, 0x27u, 0xb2u, 0xfau, 0xa9u,
    0x90u, 0x28u, 0x00u, 0x23u, 0x00u, 0xb0u, 0x01u, 0xf3u, 0x79u, 0x70u, 0x9au, 0xe0u,
    0x38u, 0x88u, 0xb0u, 0xf2u, 0xa1u, 0x79u, 0xa4u, 0xd3u, 0xe7u, 0x45u, 0x4du, 0x34u,
    0xffu, 0xf7u, 0xb3u, 0xfdu, 0x3au, 0x7fu, 0x1bu, 0xf7u, 0x6bu, 0x91u, 0x66u, 0xbfu,
    0xb2u, 0xdfu, 0xedu, 0xafu, 0x3fu, 0xeau, 0xd5u, 0x80u, 0x01u, 0x1cu, 0x59u, 0x9fu,
    0x81u, 0x5du, 0x02u, 0xa6u, 0x03u, 0xa2u, 0x20u, 0xe9u, 0x3fu, 0xacu, 0x44u, 0xc0u,
    0x14u, 0x00u, 0xffu, 0xf3u, 0x30u, 0xc4u, 0x13u, 0x0bu, 0xc8u, 0x4au, 0x31u, 0xb4u,
    0x3fu, 0xb2u, 0x24u, 0x0fu, 0x70u, 0xd3u, 0xc4u, 0x4du, 0xe5u, 0x9bu, 0x03u, 0x4eu,
    0xdfu, 0xe3u, 0x29u, 0x16u, 0x4fu, 0xa8u, 0x8du, 0xffu, 0xaeu, 0x8fu, 0x35u, 0xaau,
    0xbbu, 0xffu, 0xfdu, 0x9fu, 0xb3u, 0x8fu, 0xf5u, 0xaau, 0x34u, 0x48u, 0x0fu, 0xd6u,
    0xf5u, 0x55u, 0xb1u, 0x18u, 0xbdu, 0x10u, 0xa3u, 0x6au, 0xc3u, 0x17u, 0x18u, 0xc0u,
    0x22u, 0x00u, 0x8cu, 0xdau, 0x3eu, 0x2au, 0x58u, 0x07u, 0x94u, 0x58u, 0x92u, 0xfdu,
    0x79u, 0xa8u, 0xadu, 0xe6u, 0xcdu, 0xeau, 0xacu, 0xbdu, 0xffu, 0xf3u, 0x30u, 0xc4u,
    0x24u, 0x0du, 0x78u, 0x4eu, 0x1cu, 0x2cu, 0xefu, 0xf4u, 0x40u, 0x94u, 0x50u, 0xa5u,
    0x35u, 0x3au, 0xbfu, 0xf9u, 0x3fu, 0xf8u, 0x13u, 0x7fu, 0x57u, 0x4du, 0xd6u, 0x75u,
    0x35u, 0x89u, 0x1du, 0x24u, 0x11u, 0x5au, 0x94u, 0x03u, 0x26u, 0x03u, 0x58u, 0x43u,
    0x48u, 0x64u, 0xa9u, 0x4bu, 0x6au, 0x60u, 0x11u, 0x80u, 0x50u, 0x6cu, 0xffu, 0x97u,
    0x22u, 0x7cu, 0xc0u, 0x0bu, 0x11u, 0x5fu, 0xcfu, 0x2cu, 0x8au, 0xc0u, 0x44u, 0x84u,
    0x5du, 0x8bu, 0xefu, 0xdfu, 0xebu, 0xe4u, 0x6au, 0xe9u, 0xe7u, 0x96u, 0x7bu, 0xecu,
    0xabu, 0xfdu, 0xffu, 0xf3u, 0x32u, 0xc4u, 0x2fu, 0x0cu, 0xd8u, 0x4au, 0x1cu, 0x42u,
    0x57u, 0xf4u, 0x24u, 0x2cu, 0x47u, 0xabu, 0xf2u, 0x4au, 0x1cu, 0x71u, 0xfau, 0xfcu,
    0xaeu, 0xbdu, 0x46u, 0x64u, 0xe8u, 0xa7u, 0x2au, 0xc3u, 0x17u, 0x88u, 0xc0u, 0x1au,
    0x00u, 0x94u, 0xd6u, 0x90u, 0x2bu, 0xe0u, 0x06u, 0xf4u, 0x58u, 0x33u, 0x35u, 0x81u,
    0xa7u, 0x6du, 0xedu, 0x8fu, 0x55u, 0x1fu, 0x33u, 0x76u, 0xdfu, 0xbfu, 0xffu, 0x25u,
    0xfeu, 0xf7u, 0xd9u, 0xffu, 0x5eu, 0xdfu, 0xe2u, 0xd5u, 0x80u, 0x99u, 0xaeu, 0x3fu,
    0xf5u, 0xbcu, 0x9eu, 0x13u, 0x36u, 0xf2u, 0x92u, 0xf9u, 0x61u, 0xffu, 0xf3u, 0x30u,
    0xc4u, 0x3du, 0x0bu, 0xd8u, 0x4eu, 0x20u, 0x2au, 0xe7u, 0xf4u, 0x40u, 0x4bu, 0xc2u,
    0x60u, 0x0du, 0x80u, 0x50u, 0x6bu, 0x25u, 0x97u, 0x8au, 0x77u, 0x40u, 0x0bu, 0x05u,
    0x66u, 0xd0u, 0x2cu, 0xf5u, 0xe1u, 0x5cu, 0x5du, 0x1au, 0x54u, 0xbdu, 0x9fu, 0xaeu,
    0x9fu, 0xe8u, 0xaeu, 0xefu, 0xf4u, 0x74u, 0xfeu, 0xd7u, 0x6bu, 0xafu, 0xb9u, 0xfdu,
    0x6fu, 0x55u, 0x5bu, 0xb1u, 0x94u, 0x52u, 0x99u, 0x70u, 0x52u, 0x18u, 0xc0u, 0x01u,
    0x00u, 0x00u, 0xc0u, 0x28u, 0x01u, 0x0cu, 0xdcu, 0x8eu, 0x41u, 0x20u, 0xe0u, 0x03u,
    0x43u, 0x06u, 0x95u, 0xffu, 0xf3u, 0x30u, 0xc4u, 0x4eu, 0x0cu, 0x70u, 0x4au, 0x20u,
    0xeau, 0xe7u, 0xf4u, 0x40u, 0x85u, 0xd6u, 0x90u, 0xdbu, 0x16u, 0x77u, 0xedu, 0xfbu,
    0xafu, 0x55u, 0x4fu, 0x3fu, 0xffu, 0x75u, 0xdfu, 0xebu, 0x67u, 0xedu, 0xf6u, 0x47u,
    0x54u, 0xecu, 0x04u, 0xd9u, 0xe1u, 0xdfu, 0xedu, 0xbfu, 0xe0u, 0x0cu, 0xb3u, 0x0au,
    0xefu, 0xf2u, 0x3au, 0x15u, 0x77u, 0x98u, 0x36u, 0xe5u, 0x36u, 0xbdu, 0x66u, 0xeau,
    0xd3u, 0xd3u, 0x37u, 0xddu, 0xffu, 0x90u, 0xfeu, 0xb6u, 0xafu, 0x5fu, 0xeeu, 0xaau,
    0xa6u, 0x7fu, 0x8du, 0x1cu, 0x3fu, 0xf7u, 0xaau, 0xafu, 0x11u, 0xffu, 0xf3u, 0x32u,
    0xc4u, 0x5du, 0x0cu, 0x38u, 0x4au, 0x18u, 0x00u, 0xefu, 0xf6u, 0x40u, 0x81u, 0x3cu,
    0x0fu, 0xbau, 0x12u, 0x53u, 0x18u, 0xb2u, 0x46u, 0x00u, 0xf0u, 0x08u, 0x26u, 0xc2u,
    0x61u, 0xfdu, 0xc7u, 0xa0u, 0x58u, 0x70u, 0xe5u, 0xaau, 0xfdu, 0x4eu, 0xdfu, 0x54u,
    0xaau, 0x7au, 0xffu, 0xeeu, 0x8fu, 0xbfu, 0xfdu, 0x6bu, 0xf1u, 0xacu, 0xfeu, 0xe1u,
    0x8bu, 0x6fu, 0xb7u, 0x5fu, 0x6fu, 0xfeu, 0xbfu, 0xf6u, 0x55u, 0x25u, 0x43u, 0x0fu,
    0xfcu, 0xb7u, 0x59u, 0xe1u, 0x35u, 0x3fu, 0xb1u, 0x00u, 0xc9u, 0x8au, 0x00u, 0x00u,
    0x04u, 0xc0u, 0x1fu, 0x01u, 0xffu, 0xf3u, 0x30u, 0xc4u, 0x6eu, 0x09u, 0x80u, 0x36u,
    0x8au, 0x7eu, 0x0bu, 0x76u, 0x22u, 0x10u, 0xd7u, 0xdfu, 0x42u, 0xd4u, 0xf3u, 0x8cu,
    0x0cu, 0x12u, 0xb5u, 0x9fu, 0x99u, 0x75u, 0xe1u, 0x5au, 0x47u, 0x72u, 0x1au, 0xedu,
    0xebu, 0xf4u, 0x7au, 0x7eu, 0xa7u, 0xffu, 0xdbu, 0xa7u, 0xf6u, 0x3fu, 0x1bu, 0x45u,
    0xeau, 0x80u, 0x02u, 0x9au, 0x21u, 0x30u, 0x3fu, 0xbbu, 0xcbu, 0x70u, 0x11u, 0xa0u,
    0x2du, 0xe9u, 0x8au, 0xbbu, 0x8bu, 0xfcu, 0x60u, 0x08u, 0x00u, 0x66u, 0x69u, 0x04u,
    0x1au, 0xdcu, 0x71u, 0x82u, 0xa1u, 0x53u, 0x4du, 0x8bu, 0x59u, 0xe8u, 0xffu, 0xf3u,
    0x32u, 0xc4u, 0x89u, 0x0du, 0x08u, 0xfau, 0x1cu, 0x28u, 0xfeu, 0x84u, 0x64u, 0xb6u,
    0x2bu, 0x66u, 0xdfu, 0xbau, 0xecu, 0xb5u, 0x9fu, 0xf6u, 0x5fu, 0xffu, 0xfeu, 0xffu,
    0xd5u, 0xe1u, 0x9cu, 0xd1u, 0xa5u, 0x80u, 0x01u, 0x12u, 0x55u, 0xb0u, 0x1bu, 0xe5u,
    0x81u, 0xd3u, 0x07u, 0x31u, 0x36u, 0x58u, 0xccu, 0xe5u, 0x21u, 0x4cu, 0x02u, 0xc0u,
    0xa8u, 0xfdu, 0xf7u, 0x11u, 0x4fu, 0x90u, 0x93u, 0x55u, 0xc6u, 0x96u, 0xdau, 0x18u,
    0xedu, 0xcdu, 0xe8u, 0x52u, 0x1au, 0xafu, 0x67u, 0x7fu, 0xfau, 0xe9u, 0xffu, 0x67u,
    0xffu, 0x7au, 0xb6u, 0x7au, 0x0bu, 0xffu, 0xf3u, 0x30u, 0xc4u, 0x96u, 0x0cu, 0xc0u,
    0x4au, 0x1cu, 0x4au, 0xe7u, 0xf4u, 0x40u, 0x1eu, 0x40u, 0xc5u, 0xa7u, 0xb6u, 0xfau,
    0x30u, 0x00u, 0x20u, 0x01u, 0x21u, 0x89u, 0x82u, 0x00u, 0x58u, 0x98u, 0x05u, 0x02u,
    0x79u, 0x85u, 0x38u, 0x4bu, 0x98u, 0x79u, 0x09u, 0xa1u, 0x87u, 0xb0u, 0x56u, 0x9cu,
    0xb2u, 0x3cu, 0xf1u, 0x87u, 0x98u, 0x2bu, 0x18u, 0x72u, 0x05u, 0xd1u, 0x83u, 0x00u,
    0x1cu, 0x18u, 0x16u, 0x00u, 0x01u, 0x80u, 0x78u, 0x0bu, 0xa8u, 0x5bu, 0x3fu, 0x49u,
    0x38u, 0x62u, 0x58u, 0x18u, 0x13u, 0x97u, 0x0fu, 0xc4u, 0x0eu, 0x04u, 0x1du, 0xffu,
    0xf3u, 0x30u, 0xc4u, 0xa4u, 0x0cu, 0xa0u, 0x4au, 0x25u, 0x94u, 0xe7u, 0xf4u, 0x40u,
    0xffu, 0xa7u, 0xffu, 0x5au, 0x60u, 0x42u, 0x13u, 0x0du, 0x89u, 0x03u, 0x42u, 0x80u,
    0x00u, 0x2du, 0x81u, 0x80u, 0x18u, 0xd2u, 0x60u, 0x4fu, 0xf1u, 0xe1u, 0x87u, 0xb5u,
    0xc2u, 0x55u, 0x18u, 0x02u, 0x7fu, 0xe0u, 0xfcu, 0x91u, 0x81u, 0xa0u, 0x85u, 0x9au,
    0xffu, 0x0cu, 0xb1u, 0xb8u, 0x49u, 0x0fu, 0xd2u, 0xe2u, 0x68u, 0xffu, 0xc0u, 0x86u,
    0x0au, 0xb1u, 0x8eu, 0xfau, 0x37u, 0xffu, 0x99u, 0x0cu, 0x91u, 0x27u, 0x6eu, 0x43u,
    0x8eu, 0x66u, 0x1fu, 0xffu, 0x79u, 0xffu, 0xf3u, 0x32u, 0xc4u, 0xb2u, 0x0cu, 0xa0u,
    0x46u, 0x29u, 0xacu, 0x47u, 0xb2u, 0x24u, 0x11u, 0x5eu, 0xafu, 0x73u, 0x56u, 0xabu,
    0x6du, 0xbau, 0xffu, 0xffu, 0x50u, 0x3cu, 0xa5u, 0xa0u, 0x44u, 0x7fu, 0x09u, 0x89u,
    0x5du, 0x05u, 0xebu, 0xdcu, 0x7fu, 0xffu, 0xfdu, 0xfcu, 0x78u, 0x87u, 0x0au, 0x00u,
    0xe2u, 0x20u, 0xa8u, 0x2bu, 0xf0u, 0xf9u, 0xc9u, 0x00u, 0x7cu, 0xd6u, 0x0du, 0x55u,
    0x4cu, 0x41u, 0x4du, 0x45u, 0x34u, 0x2eu, 0x30u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0xffu, 0xf3u, 0x30u, 0xc4u, 0xc1u, 0x10u, 0x68u, 0x5au, 0x34u, 0x01u, 0x5eu, 0x18u,
    0x00u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0xffu, 0xf3u, 0x30u, 0xc4u, 0xc0u, 0x19u,
    0x89u, 0x5eu, 0x84u, 0x7du, 0x9au, 0x78u, 0x00u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0xffu, 0xf3u, 0x32u, 0xc4u, 0x9au, 0x00u, 0x00u, 0x03u, 0x48u, 0x01u, 0xc0u, 0x00u,
    0x00u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
    0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u, 0x55u,
};

/* ------------------------------------------------------------------ */
/* A port-provided MP3 decoder, recognised by its sentinel samples.    */
/* ------------------------------------------------------------------ */
typedef struct fake_dec {
    int left;
} fake_dec;

static int fake_accepts(const nj_u1 *data, nj_u4 len)
{
    (void)data;
    return len > 0u;
}

static nj_av_dec *fake_open(const nj_u1 *data, nj_u4 len, const nj_av_mem *mem,
                            nj_av_info *info, const char **err)
{
    fake_dec *d;

    (void)data;
    (void)err;
    d = (fake_dec *)mem->alloc(mem->ud, (nj_size)sizeof(*d));
    if (d == NULL) {
        return NULL;
    }
    d->left = 16;
    info->format = NJ_AV_AUDIO_MP3;
    info->rate = 8000u;
    info->channels = 1u;
    info->frames = 16u;
    (void)len;
    return (nj_av_dec *)d;
}

static int fake_decode(nj_av_dec *dec, nj_av_step *step)
{
    fake_dec *d = (fake_dec *)dec;
    nj_s2 *out = (nj_s2 *)(void *)step->out;

    if (d->left <= 0 || step->in == NULL || step->in_len == 0u ||
        step->out_cap < 2u) {
        return NJ_AV_ERR_END;
    }
    out[0] = (nj_s2)0x1234;
    step->in_used = 1u;
    step->out_used = 2u;
    step->frames = 1u;
    step->time_us = 0;
    d->left--;
    return NJ_AV_OK;
}

static int fake_seek(nj_av_dec *dec, nj_s8 time_us)
{
    (void)time_us;
    ((fake_dec *)dec)->left = 16;
    return NJ_AV_OK;
}

static void fake_close(nj_av_dec *dec)
{
    (void)dec;
}

static int capture_calls;
static nj_s4 captured;
static int capture_pcm(void *ud, const nj_s2 *pcm, int frames)
{
    (void)ud;
    capture_calls++;
    if (frames > 0 && pcm != NULL && capture_calls == 1) {
        captured = (nj_s4)pcm[0];
    }
    return frames;
}


/* ------------------------------------------------------------------ */
/* A port-provided video decoder.                                      */
/* ------------------------------------------------------------------ */
static int fakev_accepts(const nj_u1 *data, nj_u4 len) { (void)data; return len > 0u; }
static nj_av_dec *fakev_open(const nj_u1 *data, nj_u4 len, const nj_av_mem *mem,
                             nj_av_info *info, const char **err)
{
    (void)data; (void)len; (void)mem; (void)err;
    info->format = NJ_AV_VIDEO_H263;
    info->width = 16u;
    info->height = 16u;
    info->fps = 10u;
    info->pixfmt = NJ_AV_PIX_RGB565;
    return (nj_av_dec *)mem;      /* not dereferenced by the fake decoder */
}
static int fakev_decode(nj_av_dec *dec, nj_av_step *step)
{
    (void)dec;
    if (step->out == NULL || step->out_cap < 2u) {
        return NJ_AV_ERR_END;
    }
    step->out[0] = 0x12u;
    step->out[1] = 0x34u;
    step->out_used = 2u;
    step->frames = 1u;
    step->in_used = step->in_len;
    return NJ_AV_OK;
}
static void fakev_close(nj_av_dec *dec) { (void)dec; }

static const nj_av_video_ops fake_h263 = {
    "fake-h263", NJ_AV_VIDEO_H263, fakev_accepts, fakev_open, fakev_decode,
    fakev_close
};

static void *test_alloc(void *ud, nj_size n) { return nj_host_alloc((nj_vm *)ud, n); }
static void test_free(void *ud, void *p) { nj_host_free((nj_vm *)ud, p); }
static const nj_av_mem test_mem = { NULL, test_alloc, test_free };

/* ------------------------------------------------------------------ */
/* A port-provided AMR decoder, recognised by its sentinel samples.    */
/* ------------------------------------------------------------------ */
#define FAKE_AMR_SENTINEL ((nj_s2)0x2b2b)
#define FAKE_AMR_FRAMES   5u

static int fake_amr_accepts(const nj_u1 *data, nj_u4 len)
{
    return data != NULL && len >= 6u && memcmp(data, "#!AMR\n", 6u) == 0;
}

static nj_av_dec *fake_amr_open(const nj_u1 *data, nj_u4 len,
                                const nj_av_mem *mem, nj_av_info *info,
                                const char **err)
{
    fake_dec *d;

    if (!fake_amr_accepts(data, len)) {
        if (err) *err = "not AMR";
        return NULL;
    }
    d = (fake_dec *)mem->alloc(mem->ud, (nj_size)sizeof(*d));
    if (d == NULL) {
        return NULL;
    }
    d->left = 1;
    info->format = NJ_AV_AUDIO_AMR;
    info->rate = 8000u;
    info->channels = 1u;
    info->frames = FAKE_AMR_FRAMES * 160u;
    return (nj_av_dec *)d;
}

static int fake_amr_decode(nj_av_dec *dec, nj_av_step *step)
{
    fake_dec *d = (fake_dec *)dec;
    nj_u4 frames = FAKE_AMR_FRAMES * 160u;
    nj_u4 bytes = frames * 2u;
    nj_s2 *out = (nj_s2 *)(void *)step->out;
    nj_u4 i;

    if (d->left <= 0) {
        return NJ_AV_ERR_END;
    }
    if (out == NULL || step->out_cap < bytes) {
        return NJ_AV_ERR_AGAIN;
    }
    for (i = 0u; i < frames; i++) {
        out[i] = FAKE_AMR_SENTINEL;
    }
    step->out_used = bytes;
    step->frames = frames;
    step->in_used = step->in_len;
    d->left--;
    return NJ_AV_OK;
}

/* A provider that claims the stream, opens, and then never produces PCM - a
 * hardware decoder that wants more input than one elementary track holds. */
static int fake_amr_deaf_decode(nj_av_dec *dec, nj_av_step *step)
{
    fake_dec *d = (fake_dec *)dec;
    (void)step;
    return d->left > 0 ? NJ_AV_ERR_AGAIN : NJ_AV_ERR_END;
}

static const nj_av_audio_ops fake_amr = {
    "fake-amr", NJ_AV_AUDIO_AMR, fake_amr_accepts, fake_amr_open,
    fake_amr_decode, fake_seek, fake_close, 2u
};

static const nj_av_audio_ops fake_amr_deaf = {
    "fake-amr-deaf", NJ_AV_AUDIO_AMR, fake_amr_accepts, fake_amr_open,
    fake_amr_deaf_decode, fake_seek, fake_close, 2u
};

static const nj_av_audio_ops fake_mp3 = {
    "fake-mp3", NJ_AV_AUDIO_MP3, fake_accepts, fake_open, fake_decode,
    fake_seek, fake_close, 2u
};

/* Build a Player for `data' with the given content type.  On failure the
 * caller may inspect the pending exception (this helper does not clear it). */
static nj_ref make_player_bytes(nj_vm *vm, const nj_u1 *data, nj_u4 len,
                                const char *type)
{
    nj_ref bar, in;
    nj_value a[2], ret;

    bar = nj_byte_array_new(vm, len);
    if (bar == NULL) {
        return NULL;
    }
    memcpy(bar->u.bytes, data, len);
    in = nj_object_new(vm, "java/io/ByteArrayInputStream");
    if (in == NULL) {
        return NULL;
    }
    a[0].r = bar;
    if (nj_call_special(vm, in, "java/io/ByteArrayInputStream", "<init>",
                        "([B)V", a, NULL) != NJ_OK) {
        return NULL;
    }
    a[0].r = in;
    a[1].r = nj_string_new(vm, type);
    ret.bits = 0u;
    if (nj_call_static(vm, MEDIA_MGR, "createPlayer",
                       "(Ljava/io/InputStream;Ljava/lang/String;)L"
                       "javax/microedition/media/Player;", a, &ret) != NJ_OK) {
        return NULL;
    }
    return ret.r;
}

static nj_ref make_player(nj_vm *vm)
{
    nj_ref player = make_player_bytes(vm, mp3, (nj_u4)sizeof(mp3),
                                      "audio/mpeg");

    if (player == NULL) {
        nj_clear_exception(vm);
    }
    return player;
}

/* Compare the Player's complete output with direct decoding. A decoder may
 * consume every compressed byte on its first call and still hold many frames. */
static nj_s2 stream_pcm[65536];
static nj_s2 reference_pcm[65536];
static unsigned stream_samples, stream_channels;
static int stream_bounded, stream_calls;
static int stream_capacity, stream_queued;

static int stream_room(void *ud) { (void)ud; return stream_capacity - stream_queued; }
static int stream_queue(void *ud) { (void)ud; return stream_queued; }
static void stream_close(void *ud)
{
    (void)ud;
    stream_samples -= (unsigned)stream_queued * stream_channels;
    stream_queued = 0;
}

static int stream_write(void *ud, const nj_s2 *pcm, int frames)
{
    static const int limits[] = { 0, 1, 17, 73, 257, 5, 0, 512 };
    int n = frames;
    (void)ud;
    stream_calls++;
    if (stream_bounded) {
        if (stream_calls == 1) return 0;
        if (stream_calls == 2) return -1;
        if (stream_calls == 3) return frames + 1;
        if (n > limits[stream_calls % 8]) n = limits[stream_calls % 8];
    }
    if (stream_capacity && n > stream_capacity - stream_queued)
        n = stream_capacity - stream_queued;
    if (n < 0 || stream_samples + (unsigned)n * stream_channels > 65536u) {
        ok(0, "PCM capture fits its buffer");
        return 0;
    }
    memcpy(stream_pcm + stream_samples, pcm,
           (size_t)n * stream_channels * sizeof(*pcm));
    stream_samples += (unsigned)n * stream_channels;
    if (stream_capacity) stream_queued += n;
    return n;
}

static void *stream_alloc(void *ud, nj_size n) { (void)ud; return malloc(n); }
static void stream_free(void *ud, void *p) { (void)ud; free(p); }

static void test_streamed_pcm(int bounded, int loops, int seek_pending, int queued_mode)
{
    const nj_av_audio_ops *ops = nj_avcodec_sw_mp3();
    nj_av_mem mem = { NULL, stream_alloc, stream_free };
    nj_av_info info;
    nj_av_dec *dec;
    const char *err = NULL;
    nj_port port;
    nj_vm *vm;
    nj_ref player;
    nj_value a[2], ret;
    unsigned expected = 0, i;
    int round, step_count;
    nj_s8 seek_us = seek_pending == 2 ? 100000 : 0;

    stream_capacity = queued_mode == 1 ? 256 : queued_mode ? 6000 : 0;
    stream_queued = 0;

    memset(&info, 0, sizeof(info));
    dec = ops->open(mp3, (nj_u4)sizeof(mp3), &mem, &info, &err);
    ok(dec != NULL, "reference decoder opens");
    if (dec == NULL) return;
    stream_channels = info.channels;
    if (seek_us > 0) ok(ops->seek(dec, seek_us) == NJ_AV_OK, "reference seeks");
    for (step_count = 0; step_count < 100; step_count++) {
        nj_av_step step;
        memset(&step, 0, sizeof(step));
        step.out = (nj_u1 *)(void *)(reference_pcm + expected);
        step.out_cap = (65536u - expected) * 2u;
        (void)ops->decode(dec, &step);
        expected += step.frames * info.channels;
        if (step.frames == 0u) break;
    }
    ops->close(dec);
    ok(expected == (info.frames - (unsigned)(seek_us * info.rate / 1000000)) * info.channels
       && expected > 4096u,
       "reference spans multiple scratch buffers");
    ok(nj_port_headless(&port) == NJ_OK, "PCM test port opens");
    port.pcm_write = stream_write;
    if (queued_mode) {
        port.pcm_free = stream_room;
        port.pcm_queued = stream_queue;
        port.pcm_close = stream_close;
    }
    vm = nj_vm_create(&port, 2u * 1024u * 1024u);
    ok(vm != NULL, "PCM test VM exists");
    if (vm == NULL) { nj_port_shutdown(&port); return; }
    player = nj_root(vm, make_player(vm));
    ok(player != NULL, "real MP3 Player exists");
    if (player == NULL) goto cleanup;
    a[0].i = loops;
    ok(nj_call(vm, player, "javax/microedition/media/Player", "setLoopCount",
               "(I)V", a, NULL) == NJ_OK, "set MP3 loop count");
    /* A completed Player must remain seekable and replay the same PCM. */
    for (round = 0; round < 2; round++) {
        stream_samples = 0u;
        stream_calls = 0;
        stream_bounded = bounded;
        if (round != 0) {
            a[0].j = 0;
            ok(nj_call(vm, player, "javax/microedition/media/Player", "setMediaTime",
                       "(J)J", a, &ret) == NJ_OK && ret.j == 0,
               "seek completed MP3 back to zero");
        }
        ok(nj_call(vm, player, "javax/microedition/media/Player", "start",
                   "()V", NULL, NULL) == NJ_OK, "start streamed MP3");
        if (seek_pending) {
            a[0].j = seek_us;
            ok(nj_call(vm, player, "javax/microedition/media/Player", "setMediaTime",
                       "(J)J", a, &ret) == NJ_OK && ret.j == seek_us,
               "seek MP3 while PCM is pending");
        }
        if (queued_mode && !seek_pending) {
            for (step_count = 0; step_count < 32 && stream_queued < stream_capacity;
                 step_count++) nj_media_frame(vm);
            ok(stream_queued == stream_capacity, "device queue fills");
            stream_queued -= 123;
            nj_media_frame(vm);
            ok(nj_call(vm, player, "javax/microedition/media/Player", "getMediaTime",
                       "()J", NULL, &ret) == NJ_OK && ret.j == 123000000LL / info.rate,
               "MP3 clock follows consumed samples");
            if (queued_mode == 3) {
                nj_ref other = nj_root(vm, make_player(vm));
                ok(other != NULL, "preempting MP3 Player exists");
                if (other) {
                    ok(nj_call(vm, other, "javax/microedition/media/Player", "start",
                               "()V", NULL, NULL) == NJ_OK, "preempt MP3");
                    ok(nj_call(vm, other, "javax/microedition/media/Player", "close",
                               "()V", NULL, NULL) == NJ_OK, "return device to MP3");
                }
            } else {
                ok(nj_call(vm, player, "javax/microedition/media/Player", "stop",
                           "()V", NULL, NULL) == NJ_OK, "pause queued MP3");
                ok(nj_call(vm, player, "javax/microedition/media/Player", "start",
                           "()V", NULL, NULL) == NJ_OK, "resume queued MP3");
            }
        }
        for (step_count = 0; step_count < 2000; step_count++) {
            stream_queued -= stream_queued < 137 ? stream_queued : 137;
            nj_media_frame(vm);
            ret.i = 0;
            (void)nj_call(vm, player, "javax/microedition/media/Player", "getState",
                          "()I", NULL, &ret);
            if (ret.i != 400) break;
        }
        ok(ret.i == 300 && step_count < 2000, "MP3 reaches end of media");
        ok(stream_samples == expected * (unsigned)loops,
           "all MP3 frames reach the port for every loop");
        for (i = 0; i < stream_samples && expected > 0u; i++) {
            if (stream_pcm[i] != reference_pcm[i % expected]) break;
        }
        ok(i == stream_samples && stream_samples > 0u,
           "streamed MP3 PCM matches direct decoding byte for byte");
    }
    ok(nj_call(vm, player, "javax/microedition/media/Player", "close",
               "()V", NULL, NULL) == NJ_OK, "close streamed MP3");
cleanup:

    nj_vm_destroy(vm);
    nj_port_shutdown(&port);
}

#include "private/amr_movie_fixture.h"

/*
 * The original demuxer-only fixture has an incomplete damr and sample sizes
 * [13,12,15,14,16] containing partial AMR blocks. The old movie helper merely
 * concatenated nj_mp4 samples; the unified path validates framesPerSample and
 * each sample's block boundaries through nj_amr_mp4. Keep that refusal, and
 * exercise provider and software PCM on a valid in-memory adaptation instead.
 */
static void test_port_amr_serves_movie_track(nj_vm *vm)
{
    nj_u1 pcm[(nj_u4)M4V_AV_AUDIO_FRAMES * 320u];
    nj_u1 baseline[(nj_u4)M4V_AV_AUDIO_FRAMES * 320u];
    nj_u1 clip[NJ_TEST_AMR_MOVIE_BYTES], malformed[NJ_TEST_AMR_MOVIE_BYTES];
    nj_u4 frames, base_frames, at, i;

    memset(pcm, 0xa5, sizeof(pcm));
    ok(nj_media_movie_amr_decode(vm, m4v_av_3gp, sizeof(m4v_av_3gp),
                                 pcm, sizeof(pcm)) == 0u,
       "the original demuxer fixture is refused as malformed AMR");
    ok(nj_test_amr_movie_fixture(clip, 0), "construct five complete AMR movie samples");
    memcpy(malformed, clip, sizeof(malformed));
    at = nj_test_amr_movie_tag(malformed, sizeof(malformed), "stsz");
    ok(at != 0u, "movie AMR fixture has sample sizes");
    nj_test_amr_movie_put32(malformed + at + 20u, 12u); /* second mode-0 block is truncated */
    ok(nj_media_movie_amr_decode(vm, malformed, sizeof(malformed),
                                 pcm, sizeof(pcm)) == 0u,
       "a valid damr cannot conceal a partial AMR block at a sample boundary");
    for (i = 0; i < sizeof(pcm); ++i) if (pcm[i] != 0xa5u) break;
    ok(i == sizeof(pcm), "malformed movie AMR leaves the output untouched");

    /* Force a software-only baseline even on a host with a system decoder. */
    ok(nj_avcodec_install_audio(vm, NULL) == 0, "clear providers for software baseline");
    memset(baseline, 0, sizeof(baseline));
    base_frames = nj_media_movie_amr_decode(vm, clip, sizeof(clip), baseline,
                                            (nj_u4)sizeof(baseline));
    ok(base_frames == FAKE_AMR_FRAMES, "the built-in decoder handles all five valid blocks");

    ok(nj_avcodec_install_audio(vm, &fake_amr) > 0,
       "a port can install an AMR provider");
    {
        static const nj_u1 amr_magic[6] = { '#', '!', 'A', 'M', 'R', '\n' };
        ok(nj_avcodec_find_audio(vm, amr_magic, 6u) == &fake_amr,
           "the installed AMR provider is chosen for an #!AMR stream");
    }

    memset(pcm, 0, sizeof(pcm));
    frames = nj_media_movie_amr_decode(vm, clip, sizeof(clip), pcm,
                                       (nj_u4)sizeof(pcm));
    ok(frames == FAKE_AMR_FRAMES, "the movie's complete AMR track decodes through the provider");
    for (i = 0; i < sizeof(pcm); ++i) if (pcm[i] != 0x2bu) break;
    ok(i == sizeof(pcm), "every PCM byte comes from the installed provider");

    /* A provider that claims the stream and then delivers nothing usable must
     * not make the movie silent: the built-in decoder takes over and produces
     * exactly what it produces with no port provider installed. */
    /* Remove the successful provider: fallback tries earlier providers too. */
    ok(nj_avcodec_install_audio(vm, NULL) == 0, "remove the successful AMR provider");
    ok(nj_avcodec_install_audio(vm, &fake_amr_deaf) > 0,
       "a provider that yields no PCM can be installed");
    memset(pcm, 0, sizeof(pcm));
    frames = nj_media_movie_amr_decode(vm, clip, sizeof(clip), pcm,
                                       (nj_u4)sizeof(pcm));
    ok(frames != 0u && frames == base_frames,
       "a provider that yields nothing falls back to the built-in decoder");
    ok(frames != 0u &&
       memcmp(pcm, baseline, (size_t)frames * 320u) == 0,
       "the fallback PCM matches the built-in decoder byte for byte");

    nj_avcodec_reset(vm);
    {
        static const nj_u1 amr_magic[6] = { '#', '!', 'A', 'M', 'R', '\n' };
        ok(nj_avcodec_find_audio(vm, amr_magic, 6u) == nj_avcodec_sw_amr(),
           "resetting the registry restores the software AMR provider");
    }
}

int main(void)
{
    nj_port port;
    nj_vm *vm;
    const nj_av_audio_ops *found;
    nj_value a[2];

    memset(&port, 0, sizeof(port));
    if (nj_port_headless(&port) != NJ_OK) {
        fprintf(stderr, "FAIL: headless port\n");
        return 1;
    }
    port.pcm_write = capture_pcm;
    vm = nj_vm_create(&port, 2u * 1024u * 1024u);
    if (vm == NULL) {
        fprintf(stderr, "FAIL: vm\n");
        return 1;
    }

    /* The built-in Layer III decoder is registered and finds a real stream. */
    ok(nj_avcodec_sw_mp3() != NULL, "the software MP3 provider exists");
    found = nj_avcodec_find_audio(vm, mp3, (nj_u4)sizeof(mp3));
    ok(found == nj_avcodec_sw_mp3(), "the built-in MP3 decoder is chosen");

    /* A stream no provider knows is refused by the lookup. */
    {
        static const nj_u1 junk[8] = { 0u, 1u, 2u, 3u, 29u, 55u, 89u, 233u };
        ok(nj_avcodec_find_audio(vm, junk, (nj_u4)sizeof(junk)) == NULL,
           "an unknown stream finds no audio provider");
    }

    /* A port's AMR decoder must serve a movie's sound track as well. */
    test_port_amr_serves_movie_track(vm);

    /* A port's video decoder replaces the built-in one the same way. */
    ok(nj_avcodec_install_video(vm, &fake_h263) > 0,
       "a port can install a video provider");
    ok(nj_avcodec_find_video(vm, mp3, 2u) == &fake_h263,
       "the installed video provider is chosen first");
    ok(nj_avcodec_install_video(vm, NULL) == 0,
       "removing every video provider empties the table");
    ok(nj_avcodec_find_video(vm, mp3, 2u) == NULL,
       "with the table empty no video provider is found");

    /* Install the port's decoder: it must win over the built-in one. */
    ok(nj_avcodec_install_audio(vm, &fake_mp3) > 0,
       "a port can install an audio provider (returns the new count)");
    found = nj_avcodec_find_audio(vm, mp3, (nj_u4)sizeof(mp3));
    ok(found == &fake_mp3, "the installed provider is chosen over the built-in");

    /* And createPlayer() must hand the stream to it. */
    {
        nj_ref player = make_player(vm);
        nj_value args[2];
        nj_field *f;

        ok(player != NULL, "createPlayer() builds an MP3 Player");
        if (player != NULL) {
            args[0].i = 0;
            (void)nj_call(vm, player, "javax/microedition/media/Player",
                          "realize", "()V", NULL, NULL);
            (void)nj_call(vm, player, "javax/microedition/media/Player",
                          "prefetch", "()V", NULL, NULL);
            (void)nj_call(vm, player, "javax/microedition/media/Player",
                          "start", "()V", NULL, NULL);
            f = nj_field_lookup(vm, "javax/microedition/media/Player",
                                "pAvK", "Z", 0);
            ok(f != NULL && nj_field_read_int(vm, player, f) == 1,
               "the Player is rendered by an nj_avcodec provider");
            {
                int i;

                for (i = 0; i < 40; i++) {
                    nj_media_frame(vm);
                }
            }
            ok(captured == 0x1234,
               "the port's samples reach the device");
            (void)args;
        }
    }


    /* MPEG-4 Part 2 goes through the provider seam now.  The table was
     * emptied above while testing a port's override, so reinstating the
     * compiled-in defaults first keeps this a test of the real registry. */
    {
        nj_ref player;
        nj_field *f;
        nj_s4 pushed = -1;

        nj_avcodec_reset(vm);
        ok(nj_avcodec_sw_m4v() != NULL,
           "the software MPEG-4 Part 2 provider exists");
        ok(nj_avcodec_find_video(vm, m4v_clip_3gp,
                                 (nj_u4)sizeof(m4v_clip_3gp))
               == nj_avcodec_sw_m4v(),
           "an mp4v container finds the MPEG-4 Part 2 provider");
        player = make_player_bytes(vm, m4v_clip_3gp,
                                   (nj_u4)sizeof(m4v_clip_3gp), "video/3gpp");
        ok(player != NULL && !nj_has_exception(vm),
           "createPlayer() builds an MPEG-4 Part 2 Player");
        if (player != NULL) {
            (void)nj_call(vm, player, "javax/microedition/media/Player",
                          "realize", "()V", NULL, NULL);
            (void)nj_call(vm, player, "javax/microedition/media/Player",
                          "prefetch", "()V", NULL, NULL);
            (void)nj_call(vm, player, "javax/microedition/media/Player",
                          "start", "()V", NULL, NULL);
            nj_media_frame(vm);
            f = nj_field_lookup(vm, "javax/microedition/media/Player",
                                "pPushed", "I", 0);
            pushed = f != NULL ? nj_field_read_int(vm, player, f) : -1;
            ok(pushed == 1,
               "the MPEG-4 Part 2 Player pumps one sample per frame");
        }
        /* The same container with an avc1 sample entry is a codec no
         * provider claims: createPlayer() must still raise MediaException
         * rather than hand back a Player that cannot decode. */
        {
            nj_ref bad = make_player_bytes(vm, m4v_clip_avc1,
                                           (nj_u4)sizeof(m4v_clip_avc1),
                                           "video/3gpp");
            const char *descr = nj_exception_describe(vm);

            ok(bad == NULL && nj_has_exception(vm) != 0 && descr != NULL &&
               strstr(descr, "MediaException") != NULL,
               "an unknown video codec still answers MediaException");
            nj_clear_exception(vm);
        }
    }

    nj_vm_destroy(vm);
    nj_port_shutdown(&port);
    test_streamed_pcm(0, 1, 0, 0);
    test_streamed_pcm(1, 1, 0, 0);
    test_streamed_pcm(1, 2, 0, 0);
    test_streamed_pcm(1, 1, 1, 0);
    test_streamed_pcm(1, 1, 2, 0);
    test_streamed_pcm(0, 1, 0, 1);    /* reuse scratch after pause */
    test_streamed_pcm(0, 1, 0, 2);    /* seek decoder past discarded scratch */
    test_streamed_pcm(0, 1, 0, 3);    /* another Player takes and returns PCM */
    test_streamed_pcm(0, 1, 2, 2);    /* seek while old audio is queued */
    printf("test_avcodec: %d checks, %d failure(s)\n", checks, fails);
    return fails == 0 ? 0 : 1;
}
