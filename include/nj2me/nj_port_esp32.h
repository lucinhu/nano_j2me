/*
 * nano_j2me - nj_port_esp32.h
 *
 * The built-in ESP32-S3 (ESP-IDF) port.  The generic port contract and every
 * shared callback live in nj_port.h; only the ESP32-specific configuration and
 * constructors are declared here.
 */
#ifndef NJ_PORT_ESP32_H
#define NJ_PORT_ESP32_H

#include "nj_port.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ESP-IDF port for ESP32-S3 (SPI/RGB LCD + GPIO buttons).  Configure it with
 * nj_port_esp32_config before calling nj_port_esp32(). */
typedef struct nj_port_esp32_config {
    int pin_sclk, pin_mosi, pin_cs, pin_dc, pin_rst, pin_bl;
    int spi_host;             /* SPI2_HOST / SPI3_HOST */
    int clock_hz;
    int panel_w, panel_h;
    int offset_x, offset_y;
    int invert_colors;
    int backlight_on_level;
    /* Buttons: map NJ_KEY_* -> GPIO number, -1 to disable. */
    int button_gpio[NJ_KEY_COUNT];
    int button_active_low;
    /* Optional I2S audio out; set audio_bclk < 0 to disable. */
    int audio_bclk, audio_ws, audio_dout;
    const char *rms_partition;   /* e.g. "storage" for RecordStore   */
    const char *jar_partition;   /* e.g. "jar" for the embedded game */
} nj_port_esp32_config;

nj_status nj_port_esp32_config_default(nj_port_esp32_config *out);
nj_status nj_port_esp32(nj_port *out, const nj_port_esp32_config *cfg);

#ifdef __cplusplus
}
#endif

#endif /* NJ_PORT_ESP32_H */
