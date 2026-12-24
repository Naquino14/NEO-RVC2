#include "ledtach.h"

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <nrvc2_errno.h>
#include <math.h>
 #include <stdio.h>
 #include <string.h>

#include "../roles.h"

// uhh this is tricky but until I come up with a solution, just conditionally compile this out if
// the ledtach device isnt enabled

#if defined(CONFIG_LED_STRIP) && defined(CONFIG_EN_DEV_LEDTACH)

LOG_MODULE_REGISTER(ledtach);

#define CHAINLEN (DT_PROP(DT_ALIAS(ledtach), chain_length))
static const size_t chainlen = CHAINLEN;

// buffer for DMA
static struct led_rgb pixels[CHAINLEN];

// Current config for LED tachometer. 
static ledtach_conf_t conf;

// update thread
#define UPDATE_STRIP_THREAD_STACK_SIZE 512
#define UPDATE_STRIP_THREAD_PRIO 8
static void update_strip_ep(void*, void*, void*);
K_THREAD_STACK_DEFINE(update_strip_thread_sa, UPDATE_STRIP_THREAD_STACK_SIZE);
static struct k_thread update_strip_thread_data;
static k_tid_t update_strip_tid = NULL;

static unsigned int tach;
// use a mutex for once instead of a sem
static K_MUTEX_DEFINE(tach_lock);

static unsigned int gear;
static K_MUTEX_DEFINE(gear_lock);

static unsigned int rpm_osp_to_pix_idx(float x, float o) {
    float frac = ((float)CHAINLEN) / o;
    return ((unsigned int)(x * frac));
}

static unsigned int rpm_osp_to_color_third(float x, float o) {
    return ((unsigned int)(3.0f * x / (o + 1.0f)));
}

static void rpm_osp_dim(struct led_rgb* c, float x, float o) {
    float mod = fmod(x, o / ((float)CHAINLEN));
    float frac = 255 * ((float)CHAINLEN) / o;
    float dim = mod * frac;
    c->b = ((uint8_t)(((float)c->b) * dim / 255));
    c->g = ((uint8_t)(((float)c->g) * dim / 255));
    c->r = ((uint8_t)(((float)c->r) * dim / 255));
}

static atomic_t rdy = ATOMIC_INIT(false);
bool ledtach_rdy() {
    return (bool)atomic_get(&rdy);
}

int ledtach_conf(const char* file) {
    if (file == NULL) {
        // use Kconfig options
        conf.maxbright = CONFIG_LEDTACH_MAXBRIGHT;
        conf.max_rpm = CONFIG_LEDTACH_MAXRPM;
        conf.ngears = CONFIG_LEDTACH_NGEARS;

        conf.osp[0] = CONFIG_LEDTACH_OSP;

        conf.refresh_period_ms = (unsigned int)CONFIG_LEDTACH_REFRESH_PERIOD;
        conf.flash_period_ms = (unsigned int)CONFIG_LEDTACH_FLASH_PERIOD;
        
        if (sscanf(CONFIG_LEDTACH_COLOR_LOW_RPM,  "%hhu, %hhu, %hhu", &conf.colors[0].r, &conf.colors[0].g, &conf.colors[0].b) < 3)
            return -EINVAL;
        
        if (sscanf(CONFIG_LEDTACH_COLOR_MED_RPM,  "%hhu, %hhu, %hhu", &conf.colors[1].r, &conf.colors[1].g, &conf.colors[1].b) < 3)
            return -EINVAL;
        
        if (sscanf(CONFIG_LEDTACH_COLOR_HIGH_RPM, "%hhu, %hhu, %hhu", &conf.colors[2].r, &conf.colors[2].g, &conf.colors[2].b) < 3)
            return -EINVAL;

        if (sscanf(CONFIG_LEDTACH_COLOR_FLASH,    "%hhu, %hhu, %hhu", &conf.colors[3].r, &conf.colors[3].g, &conf.colors[3].b) < 3)
            return -EINVAL;

        #if defined(LEDTACH_G2_OSP)
        conf.osp[1] = CONFIG_LEDTACH_G2_OSP;
        #endif

        #if defined(LEDTACH_G3_OSP)
        conf.osp[2] = CONFIG_LEDTACH_G3_OSP;
        #endif

        #if defined(LEDTACH_G4_OSP)
        conf.osp[3] = CONFIG_LEDTACH_G4_OSP;
        #endif

        #if defined(LEDTACH_G5_OSP)
        conf.osp[4] = CONFIG_LEDTACH_G5_OSP;
        #endif

        #if defined(LEDTACH_G6_OSP)
        conf.osp[5] = CONFIG_LEDTACH_G6_OSP;
        #endif

        #if defined(LEDTACH_G7_OSP)
        conf.osp[6] = CONFIG_LEDTACH_G7_OSP;
        #endif

        #if defined(LEDTACH_G8_OSP)
        conf.osp[7] = CONFIG_LEDTACH_G8_OSP;
        #endif

        #if defined(LEDTACH_G9_OSP)
        conf.osp[8] = CONFIG_LEDTACH_G9_OSP;
        #endif

        #if defined(LEDTACH_G10_OSP)
        conf.osp[9] = CONFIG_LEDTACH_G10_OSP;
        #endif
    } else
        return -EIO; // NYI. pretend SD card isnt working...

    return 0;
}

int ledtach_init() {
    int ret = ledtach_stop();
    if (ret < 0)
        return ret;

    update_strip_tid = k_thread_create(&update_strip_thread_data, 
        update_strip_thread_sa, K_THREAD_STACK_SIZEOF(update_strip_thread_sa),
        update_strip_ep, NULL, NULL, NULL,
        UPDATE_STRIP_THREAD_PRIO, 0, K_NO_WAIT);

    atomic_set(&rdy, true);
    return 0;
}

int ledtach_stop() {
    atomic_set(&rdy, false);
    
    if (update_strip_tid != NULL)
        k_thread_join(&update_strip_thread_data, K_FOREVER);

    memset(pixels, 0x0, sizeof(pixels));
    int ret = led_strip_update_rgb(role_devs->dev_ledtach, pixels, role_devs->dev_ledtach_chainlen);
    if (ret < 0) {
        LOG_ERR("Error zeroing LEDTACH: %d", ret);
        role_devs->dev_ledtach_stat = DEVSTAT_ERR;
        return ret;
    }

    gear = 0; // force set, dont lock. 
    // This means reconfiguration should be disabled when the car is in forward gear. gear = 0 means park, neutral, or reverse. 
    return 0;
}

int ledtach_pix_set(unsigned int idx, struct led_rgb newcolor) {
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
    if (!atomic_get(&rdy))
        return -ENOINIT;
    
    if (role_devs->dev_ledtach_stat != DEVSTAT_RDY)
        return -EDEVNOTRDY;
    
    int ret = led_strip_update_rgb(role_devs->dev_ledtach, pixels, chainlen);
    if (ret < 0)
        return ret;

    return 0;
}

int ledtach_set_rpm(unsigned int rpm, k_timeout_t timeout) {
    if (!atomic_get(&rdy))
        return -ENOINIT;

    if (role_devs->dev_ledtach_stat != DEVSTAT_RDY)
        return -EDEVNOTRDY;

    int ret = k_mutex_lock(&tach_lock, timeout);
    if (ret < 0)
        return ret;
    
    tach = rpm;

    k_mutex_unlock(&tach_lock);
    
    return 0; 
}

int ledtach_set_gear(unsigned int newgear, k_timeout_t timeout) {
    if (!atomic_get(&rdy))
        return -ENOINIT;

    if (role_devs->dev_ledtach_stat != DEVSTAT_RDY)
        return -EDEVNOTRDY;

    if (newgear > conf.ngears)
        return -EINVAL;

    int ret = k_mutex_lock(&gear_lock, timeout);
    if (ret < 0)
        return ret;
    
    gear = newgear;

    k_mutex_unlock(&gear_lock);
    
    return 0; 
}

static void update_strip_ep(void*, void*, void*) {
    while (atomic_get(&rdy)) {
        // copy current rpm
        int ret = k_mutex_lock(&tach_lock, K_NO_WAIT);
        if (ret < 0) {
            k_msleep(conf.refresh_period_ms); 
            continue;
        }

        unsigned int cur_rpm = tach;

        k_mutex_unlock(&tach_lock);

        // get current gear
        ret = k_mutex_lock(&gear_lock, K_NO_WAIT);
        if (ret < 0) {
            k_msleep(conf.refresh_period_ms);
            continue;
        }

        unsigned int cur_gear = gear;

        k_mutex_unlock(&gear_lock);

        if (cur_gear == 0) {
            // car is in park, reverse, or neutral. clear strip
            for (unsigned int i = 0; i < CHAINLEN; i++)
                ledtach_pix_set(i, (struct led_rgb)RGB(0, 0, 0));

            ret = ledtach_flush();
            if (ret < 0) {
                LOG_ERR("Error flushing tach LED strip DMA: %d. Deinitializing...", ret);
                atomic_set(&rdy, false);
                continue;
            }
            
            k_msleep(conf.refresh_period_ms);
            continue;
        }

        // get current optimal shift point based on gear
        unsigned int cur_osp = conf.osp[cur_gear - 1];

        // clamp rpm value 
        cur_rpm = cur_rpm > cur_osp ? cur_osp : cur_rpm;
        
        // get current pixel index
        unsigned int cur_pix = rpm_osp_to_pix_idx((float)cur_rpm, (float)cur_osp);
        // clamp
        cur_pix = cur_pix > (CHAINLEN - 1) ? (CHAINLEN - 1) : cur_pix;

        // get current color index
        unsigned int cur_col = rpm_osp_to_color_third((float)cur_rpm, (float)cur_osp);

        // set each pixel on the strip
        for (unsigned int i = 0; i < CHAINLEN; i++) {
            if (cur_osp <= cur_rpm && (k_uptime_get() / conf.flash_period_ms) & 1)
                ledtach_pix_set(i, conf.colors[(sizeof(conf.colors) / sizeof(struct led_rgb)) - 1]);
            else {
                if (i < cur_pix) // less than current pixel
                    ledtach_pix_set(i, conf.colors[cur_col]); // set color to current color
                else if (i == cur_pix) { // current pixel
                    // set color to current color and dim
                    ledtach_pix_set(i, conf.colors[cur_col]);
                    rpm_osp_dim(&pixels[i], (float)cur_rpm, (float)cur_osp);
                } else  // greater than current pixel
                    ledtach_pix_set(i, (struct led_rgb)RGB(0, 0, 0)); // turn off
            }
        }

        ret = ledtach_flush();
        if (ret < 0) {
            LOG_ERR("Error flushing tach LED strip DMA: %d. Deinitializing...", ret);
            atomic_set(&rdy, false);
            continue;
        }
        
        k_msleep(conf.refresh_period_ms); 
    }
}

#endif
