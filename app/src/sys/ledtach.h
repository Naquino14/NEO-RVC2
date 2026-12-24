#ifndef LEDTACH_H
#define LEDTACH_H

#include <zephyr/kernel.h>
#include <zephyr/drivers/led_strip.h>
#include <stdbool.h>

#define RGB(_r, _g, _b) { .r = (_r), .g = (_g), .b = (_b) }
#define SCALE_MAXBRIGHT(x) ((uint8_t)(((uint16_t)(x) * CONFIG_LEDTACH_MAXBRIGHT + 127) / 255))

// FUTURE: I want this config to be reconfigurable by a file and not be tied to firmware. 
// This struct is here to do just that
/**
 * This struct holds configuration information that can be adjusted on the fly
 * for the LED Tachometer system. 
 */
typedef struct {
    unsigned int maxbright;         // Max Brightness of LED strip
    unsigned int ngears;            // Number of gears in transmission
    unsigned int max_rpm;           // Absolute maximum engine RPM
    unsigned int redline_rpm;       // Where redline starts
    struct led_rgb colors[4];       // The color pallette, 0 is low, 1 is medium, 2 is high, and 3 is flash
    unsigned int osp[10];           // The array of Optimal Shift Points for the transmission.
    unsigned int refresh_period_ms; // The minimum refresh period of the LED strip
    unsigned int flash_period_ms;   // The minimum flash period when RPM goes past OSP. 
} ledtach_conf_t;

/**
 * NOT YET IMPLEMENTED, USE `path = NULL` FOR HARDCODED VALUES
 * 
 * Configures the system with settings file pointed to by `path`
 * @param path the path to the config file on the SD card (requires storage sys to be ready)
 * 
 * @retval 0 on success
 * @retval negative error code (from SD sys) on error
 */
int ledtach_conf(const char* path);

/**
 * Initialize the system and thread to set led strips. 
 * If the system was init'd already, this waits indefinitely for the running LED strip thread.
 * 
 * @retval 0 on success
 * @retval negative error code (from `led_strip_update_rgb`) on failure.
 */
int ledtach_init();

/**
 * Stop and deinit the ledtach system and thread.
 * 
 * @retval 0 on success
 * @retval negative error code (from `led_strip_update_rgb`) on failure.
 */
int ledtach_stop();

/**
 * Set the current RPM. This is thread safe (when using K_NO_WAIT)!
 * 
 * @param rpm the vehicle's reported RPM
 * @param timeout the timeout period to wait for the mutex, which shouldnt be more than the refresh period I think.
 * 
 * @retval 0 on success
 * @retval -ENOINIT if this system is not ready (not initialized)
 * @retval -EDEVNOTRDY if the LED strip DMA device is not ready
 * @retval -EBUSY if a timeout of `K_NO_WAIT` is used and the RPM mutex is locked
 * @retval -EAGAIN if the waiting period timed out
 */
int ledtach_set_rpm(unsigned int rpm, k_timeout_t timeout);

/**
 * Set the current gear. This is thread safe (when using K_NO_WAIT)!
 * 
 * @param newgear the new gear number
 * @param timeout the timeout period to wait for the mutex, which shouldnt be more than the refresh period I think.
 *
 * @retval 0 on success
 * @retval -EINVAL if the gear number is greater than the number of gears set in the config
 * @retval -ENOINIT if this system is not ready (not initialized)
 * @retval -EDEVNOTRDY if the LED strip DMA device is not ready
 * @retval -EBUSY if a timeout of `K_NO_WAIT` is used and the gear mutex is locked
 * @retval -EAGAIN if the waiting period timed out
 */
int ledtach_set_gear(unsigned int newgear, k_timeout_t timeout);

/**
 * DEBUG ONLY, forcefully set a pixel `idx` to a color. 
 * 
 * @param idx the pixel index to set
 * @param newcolor the color to set
 * 
 * @retval 0 on success
 * @retval -ENOINIT if system is not ready
 * @retval -EDEVNOTRDY if the LED strip DMA device is not ready
 * @retval -EINVAL if the index is out of bounds
 */
int ledtach_pix_set(unsigned int idx, struct led_rgb newcolor);

/**
 * DEBUG ONLY, flushes the current LED buffer to DMA and forces a refresh.
 * 
 * @retval 0 on success
 * @retval -ENOINIT if system is not ready
 * @retval -EDEVNOTRDY if the LED strip DMA device is not ready
 */
int ledtach_flush();

/**
 * Gets if the LED Tachometer system is ready. This is thread safe!
 */
bool ledtach_rdy();

#endif