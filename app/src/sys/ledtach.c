#include "ledtach.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <nrvc2_errno.h>

#include "../roles.h"

LOG_MODULE_REGISTER(ledtach);

static const size_t chainlen = DT_PROP(DT_ALIAS(ledtach), chain_length);
static struct led_rgb pixels[DT_PROP(DT_ALIAS(ledtach), chain_length)];

static ledtach_conf_t conf;

static bool rdy = false;
bool ledtach_rdy() {
    return rdy;
}

int ledtach_conf(const char* file) {
    if (file == NULL) {
        // use Kconfig options
        conf.maxbright = CONFIG_LEDTACH_MAXBRIGHT;
        conf.max_rpm = CONFIG_LEDTACH_MAXRPM;
        conf.ngears = CONFIG_LEDTACH_NGEARS;
        
        if (sscanf(CONFIG_LEDTACH_COLOR_LOW_RPM,  "%hhu, %hhu, %hhu", &conf.colors[0].r, &conf.colors[0].g, &conf.colors[0].b) < 3)
            return -EINVAL;
        
        if (sscanf(CONFIG_LEDTACH_COLOR_MED_RPM,  "%hhu, %hhu, %hhu", &conf.colors[1].r, &conf.colors[1].g, &conf.colors[1].b) < 3)
            return -EINVAL;
        
        if (sscanf(CONFIG_LEDTACH_COLOR_HIGH_RPM, "%hhu, %hhu, %hhu", &conf.colors[2].r, &conf.colors[2].g, &conf.colors[2].b) < 3)
            return -EINVAL;

        if (sscanf(CONFIG_LEDTACH_COLOR_FLASH,    "%hhu, %hhu, %hhu", &conf.colors[3].r, &conf.colors[3].g, &conf.colors[3].b) < 3)
            return -EINVAL;
    } else
        return -EIO; // NYI. pretend SD card isnt working...

    return 0;
}

int ledtach_init() {
    memset(pixels, 0x0, sizeof(pixels));
    int ret = led_strip_update_rgb(role_devs->dev_ledtach, pixels, role_devs->dev_ledtach_chainlen);
    if (ret < 0) {
        LOG_ERR("Error zeroing LEDTACH: %d", ret);
        role_devs->dev_ledtach_stat = DEVSTAT_ERR;
        return ret;
    }

    rdy = true;
    return 0;
}

int ledtach_pix_set(size_t idx, struct led_rgb newcolor) {
    if (!rdy)
        return -ENOINIT;

    if (role_devs->dev_ledtach_stat != DEVSTAT_RDY)
        return -EDEVNOTRDY;

    if (idx > chainlen - 1)
        return -EINVAL;
    
    // map to max brightness
    newcolor.b = SCALE_MAXBRIGHT(newcolor.b);
    newcolor.g = SCALE_MAXBRIGHT(newcolor.g);
    newcolor.r = SCALE_MAXBRIGHT(newcolor.r);

    memcpy(&pixels[idx], &newcolor, sizeof(struct led_rgb));

    return 0;
}

int ledtach_flush() {
    if (!rdy)
        return -ENOINIT;
    
    if (role_devs->dev_ledtach_stat != DEVSTAT_RDY)
        return -EDEVNOTRDY;

    
    int ret = led_strip_update_rgb(role_devs->dev_ledtach, pixels, chainlen);
    if (ret < 0)
        return ret;

    return 0;
}