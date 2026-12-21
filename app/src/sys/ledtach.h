#ifndef LEDTACH_H
#define LEDTACH_H

#include <zephyr/drivers/led_strip.h>
#include <stdbool.h>

#define RGB(_r, _g, _b) { .r = (_r), .g = (_g), .b = (_b) }
#define SCALE_MAXBRIGHT(x) ((uint8_t)(((uint16_t)(x) * CONFIG_LEDTACH_MAXBRIGHT + 127) / 255))

// FUTURE: I want this config to be reconfigurable by a file and not be tied to firmware. 
// This struct is here to do just that
typedef struct {
    uint8_t maxbright;
    uint8_t ngears;
    unsigned int max_rpm;
    unsigned int redline_rpm;
    struct led_rgb colors[4];
} ledtach_conf_t;

int ledtach_conf(const char* path);

int ledtach_init();

int ledtach_pix_set(size_t idx, struct led_rgb newcolor);

int ledtach_flush();

bool ledtach_rdy();

#endif