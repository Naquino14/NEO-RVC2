#include "roles.h"

#include <zephyr/logging/log.h>
#include <zephyr/fs/fs.h>
#include <zephyr/storage/disk_access.h>
#include <zephyr/drivers/display.h>
#include <zephyr/shell/shell.h>
#include <nrvc2_security.h>

#include "sys/nrvc2_can.h"
#include "sys/comms.h"
#include "sys/ledtach.h"

const char *FOB_STR = "FOB-COMMANDER-XMTR";
const char *TRC_STR = "TRACK-CONTROL-XPDR";

#if CONFIG_EN_GPIO_LED0
#define LED0_NODE DT_ALIAS(led0)
const struct gpio_dt_spec led0 = GPIO_DT_SPEC_GET(LED0_NODE, gpios);
#endif

#if CONFIG_EN_GPIO_SW0
#define SW0_NODE DT_ALIAS(sw0)
const struct gpio_dt_spec sw0 = GPIO_DT_SPEC_GET(SW0_NODE, gpios);
#endif

#if CONFIG_EN_DEV_LORA
#define LORA_NODE DT_NODELABEL(lora0)
const struct device * const lora = DEVICE_DT_GET(LORA_NODE);
#endif

#if defined(CONFIG_DEVICE_ROLE) && (CONFIG_DEVICE_ROLE == DEF_ROLE_FOB)

#if CONFIG_EN_DEV_DISPLAY
#define DISPLAY_NODE DT_CHOSEN(zephyr_display)
const struct device * const display = DEVICE_DT_GET(DISPLAY_NODE);
#endif

static role_devs_t m_role_devs_fob = {
#if CONFIG_EN_GPIO_LED0
    .gpio_led0 = &led0,
    .gpio_led0_stat = DEVSTAT_NOT_RDY,
#else
    .gpio_led0 = NULL,
    .gpio_led0_stat = DEVSTAT_NOTINSTALLED,
#endif

#if CONFIG_EN_GPIO_SW0
    .gpio_sw0 = &sw0,
    .gpio_sw0_stat = DEVSTAT_NOT_RDY,
#else
    .gpio_sw0 = &sw0,
    .gpio_sw0_stat = DEVSTAT_NOTINSTALLED,
#endif

#if CONFIG_EN_DEV_LORA
    .dev_lora = lora,
    .dev_lora_stat = DEVSTAT_NOT_RDY,
#else
    .dev_lora = NULL,
    .dev_lora_stat = DEVSTAT_NOTINSTALLED,
#endif

#if CONFIG_EN_DEV_DISPLAY
    .dev_display = display,
    .gpio_blight = NULL,
    .dev_display_stat = DEVSTAT_NOT_RDY,
    .gpio_blight_stat = DEVSTAT_NOTINSTALLED,
#else
    .dev_display = NULL,
    .gpio_blight = NULL,
    .dev_display_stat = DEVSTAT_NOTINSTALLED,
    .gpio_blight_stat = DEVSTAT_NOTINSTALLED,
#endif

    .dev_can0 = NULL,
    .dev_can0_stat  = DEVSTAT_NOTINSTALLED,

    .dev_can1 = NULL,
    .dev_can1_stat = DEVSTAT_NOTINSTALLED,

    .dev_i2s = NULL,
    .dev_i2s_stat = DEVSTAT_NOTINSTALLED,

    .dev_ufirebirdii = NULL,
    .dev_ufirebirdii_stat = DEVSTAT_NOTINSTALLED,

    .dev_ledtach = NULL,
    .dev_ledtach_stat = DEVSTAT_NOTINSTALLED,
    .dev_ledtach_chainlen = 0,

#if CONFIG_EN_DEV_SDHC
    .dev_sdcard_stat = DEVSTAT_NOT_RDY,
#else
    .dev_sdcard_stat = DEVSTAT_NOTINSTALLED
#endif
};
role_devs_t* role_devs = &m_role_devs_fob;

#elif defined(CONFIG_DEVICE_ROLE) && (CONFIG_DEVICE_ROLE == DEF_ROLE_TRC)

#if CONFIG_EN_DEV_DISPLAY
#define DISPLAY_NODE DT_CHOSEN(zephyr_display)
const struct device * const display = DEVICE_DT_GET(DISPLAY_NODE);
#define BLIGHT_NODE DT_ALIAS(blight)
const struct gpio_dt_spec blight = GPIO_DT_SPEC_GET(BLIGHT_NODE, gpios);
#endif

#if CONFIG_EN_DEV_I2S
#define I2S_NODE DT_ALIAS(i2s_tx)
const struct device * const i2s = DEVICE_DT_GET(I2S_NODE);
#endif

#if CONFIG_EN_DEV_UFIREBIRDII
#define UFIREBIRDII_NODE DT_ALIAS(ufirebirdii)
const struct device * const ufirebirdii = DEVICE_DT_GET(UFIREBIRDII_NODE);
#endif

#if CONFIG_EN_DEV_CAN0
#define CAN0_NODE DT_ALIAS(can0) 
const struct device * const can0 = DEVICE_DT_GET(CAN0_NODE);
#endif

#if CONFIG_EN_DEV_CAN1
#define CAN1_NODE DT_ALIAS(can1)
const struct device * const can1 = DEVICE_DT_GET(CAN1_NODE);
#endif

#if CONFIG_EN_DEV_LEDTACH
#define LEDTACH_NODE DT_ALIAS(ledtach)
const struct device * const ledtach = DEVICE_DT_GET(LEDTACH_NODE);
const size_t ledtach_chainlen = DT_PROP(LEDTACH_NODE, chain_length);
#endif

static role_devs_t m_role_devs_trc = {
#if CONFIG_EN_GPIO_LED0
    .gpio_led0 = &led0,
    .gpio_led0_stat = DEVSTAT_NOT_RDY,
#else
    .gpio_led0 = NULL,
    .gpio_led0_stat = DEVSTAT_NOTINSTALLED,
#endif

#if CONFIG_EN_GPIO_SW0
    .gpio_sw0 = &sw0,
    .gpio_sw0_stat = DEVSTAT_NOT_RDY,
#else
    .gpio_sw0 = &sw0,
    .gpio_sw0_stat = DEVSTAT_NOTINSTALLED,
#endif

#if CONFIG_EN_DEV_LORA
    .dev_lora = lora,
    .dev_lora_stat = DEVSTAT_NOT_RDY,
#else
    .dev_lora = NULL,
    .dev_lora_stat = DEVSTAT_NOTINSTALLED,
#endif

#if CONFIG_EN_DEV_DISPLAY
    .dev_display = display,
    .gpio_blight = &blight,
    .dev_display_stat = DEVSTAT_NOT_RDY,
    .gpio_blight_stat = DEVSTAT_NOT_RDY,
#else
    .dev_display = NULL,
    .gpio_blight = NULL,
    .dev_display_stat = DEVSTAT_NOTINSTALLED,
    .gpio_blight_stat = DEVSTAT_NOTINSTALLED,
#endif

#if CONFIG_EN_DEV_CAN0
    .dev_can0 = can0,
    .dev_can0_stat = DEVSTAT_NOT_RDY,
#else
    .dev_can0 = NULL,
    .dev_can0_stat  = DEVSTAT_NOTINSTALLED,
#endif

#if CONFIG_EN_DEV_CAN1
    .dev_can1 = can1,
    .dev_can1_stat = DEVSTAT_NOT_RDY,
#else
    .dev_can1 = NULL,
    .dev_can1_stat  = DEVSTAT_NOTINSTALLED,
#endif

#if CONFIG_EN_DEV_I2S
    .dev_i2s = i2s,
    .dev_i2s_stat = DEVSTAT_NOT_RDY,
#else
    .dev_i2s = NULL,
    .dev_i2s_stat = DEVSTAT_NOTINSTALLED,
#endif

#if CONFIG_EN_DEV_UFIREBIRDII
    .dev_ufirebirdii = ufirebirdii,
    .dev_ufirebirdii_stat = DEVSTAT_NOT_RDY,
#else
    .dev_ufirebirdii = NULL,
    .dev_ufirebirdii_stat = DEVSTAT_NOTINSTALLED,
#endif

#if CONFIG_EN_DEV_LEDTACH
    .dev_ledtach = ledtach,
    .dev_ledtach_stat = DEVSTAT_NOT_RDY,
    .dev_ledtach_chainlen = ledtach_chainlen,
#else
    .dev_ledtach = NULL,
    .dev_ledtach_stat = DEVSTAT_NOTINSTALLED,
    .dev_ledtach_chainlen = 0,
#endif

#if CONFIG_EN_DEV_SDHC
    .dev_sdcard_stat = DEVSTAT_NOT_RDY
#else
    .dev_sdcard_stat = DEVSTAT_NOTINSTALLED
#endif
};
role_devs_t* role_devs = &m_role_devs_trc;

#endif

LOG_MODULE_REGISTER(roles, LOG_LEVEL_DBG);

static bool init_common()
{ 
    const char *HASHES = "################################";
    printk("%s\n", HASHES);
    printk("#           CFG INIT           #\n");
    printk("%s\n", HASHES);

    bool rdy = true;

    // LED0
    if (role_devs->gpio_led0_stat == DEVSTAT_NOTINSTALLED)
        LOG_INF("LED0\t\tNOT INSTALLED");
    else if (!device_is_ready(role_devs->gpio_led0->port)) {
        LOG_ERR("LED device is not ready");
        role_devs->gpio_led0_stat = DEVSTAT_ERR;
        rdy = false;
    } else {
        role_devs->gpio_led0_stat = DEVSTAT_RDY;
        LOG_INF("LED0\t\tRDY");
    }
    
    // SW0
    if (role_devs->gpio_sw0_stat == DEVSTAT_NOTINSTALLED)
        LOG_INF("SW0\t\tNOT INSTALLED");
    if (!device_is_ready(role_devs->gpio_sw0->port)) {
        LOG_ERR("User switch device is not ready");
        role_devs->gpio_sw0_stat = DEVSTAT_ERR;
        rdy = false;
    } else {
        role_devs->gpio_sw0_stat = DEVSTAT_RDY;
        LOG_INF("SW0\t\tRDY");
    }
    
    // LORA
    if (role_devs->dev_lora_stat == DEVSTAT_NOTINSTALLED)
        LOG_INF("LORA\t\tNOT INSTALLED");
    else if (!device_is_ready(role_devs->dev_lora)) {
        LOG_ERR("LoRa device is not ready");
        role_devs->dev_lora_stat = DEVSTAT_ERR;
        rdy = false;
    } else {
        role_devs->dev_lora_stat = DEVSTAT_RDY;
        LOG_INF("LORA\t\tRDY");
    }

    // Display
    if (role_devs->dev_display_stat == DEVSTAT_NOTINSTALLED)
        LOG_INF("DISPLAY\t\tNOT INSTALLED");
    else if (!device_is_ready(role_devs->dev_display)) {
        LOG_ERR("Display device is not ready");
        role_devs->dev_display_stat = DEVSTAT_ERR;
        rdy = false;
    } else {
        role_devs->dev_display_stat = DEVSTAT_RDY;
        LOG_INF("DISPLAY\t\tRDY");

        // clear display
        int ret = display_blanking_on(role_devs->dev_display);
        if (ret < 0) {
            LOG_ERR("Display blanking on failed: %d", ret);
            role_devs->dev_display_stat = DEVSTAT_ERR;
            rdy = false;
        }
    }

    // SDHC
    if (role_devs->dev_sdcard_stat == DEVSTAT_NOTINSTALLED) 
        LOG_INF("SDHC\t\tNOT INSTALLED");
    else {
        do {
            const char* disk_pdrv = "SD";

            int ret = disk_access_ioctl(disk_pdrv, DISK_IOCTL_CTRL_INIT, NULL);

            if (ret < 0) {
                LOG_ERR("SD card init failed: storage init error %d", ret);
                role_devs->dev_sdcard_stat = DEVSTAT_ERR;
                rdy = false;
                break;
            }

            k_msleep(2);

            ret = disk_access_ioctl(disk_pdrv, DISK_IOCTL_CTRL_DEINIT, NULL);
            if (ret < 0) {
                LOG_ERR("SD card init failed: storage deinit error %d", ret);
                role_devs->dev_sdcard_stat = DEVSTAT_ERR;
                rdy = false;
                break;
            }

            role_devs->dev_sdcard_stat = DEVSTAT_RDY;  
            LOG_INF("SDHC\t\tRDY");
        } while (false);
    }

    // Systems
    // Security
    {
        int ret = nrvc2_security_init();
        if (ret < 0) {
            LOG_ERR("Security init failed: %d", ret);
            rdy = false;
        }

        LOG_INF("SECURITY\tRDY");
    }

    // Comms
    // requires lora to be ready to configure modem
    if (role_devs->dev_lora_stat != DEVSTAT_RDY)
        LOG_INF("COMMS\t\tDISABLED");
    else {
        int ret = comms_init();
        
        if (ret < 0) {
            LOG_ERR("Comms init failed: %d", ret);
            rdy = false;
            LOG_INF("COMMS\t\tRDY");
        }
    }

    // CAN
    {
        int ret = can_init();
        if (ret< 0) {
            LOG_ERR("CAN init failed: %d", ret);
            rdy = false;
        }

        LOG_INF("CAN\t\tRDY");
    }

    return rdy;
}


#if defined(CONFIG_DEVICE_ROLE) && (CONFIG_DEVICE_ROLE == DEF_ROLE_FOB)
static bool init_fob() {
    return true;
}

#elif defined(CONFIG_DEVICE_ROLE) && (CONFIG_DEVICE_ROLE == DEF_ROLE_TRC)

static bool init_trc_i2s() {
    if (role_devs->dev_i2s_stat == DEVSTAT_NOTINSTALLED) {
        LOG_INF("I2S\t\tNOT INSTALLED");
        return true;
    }

    int ret = device_is_ready(role_devs->dev_i2s);
    if (ret < 0) {
        LOG_ERR("I2S device is not ready");
        role_devs->dev_i2s_stat = DEVSTAT_ERR;
        return false;
    }

    role_devs->dev_i2s_stat = DEVSTAT_RDY;
    LOG_INF("I2S\t\tRDY");
    return true;
}

static bool init_trc_ufirebirdii() {
    if (role_devs->dev_ufirebirdii_stat == DEVSTAT_NOTINSTALLED) {
        LOG_INF("UFirebirdII\tNOT INSTALLED");
        return true;
    }

    int ret = device_is_ready(role_devs->dev_ufirebirdii);
    if (ret < 0) {
        LOG_ERR("UFirebirdII device is not ready");
        role_devs->dev_ufirebirdii_stat = DEVSTAT_ERR;
        return false;
    }

    role_devs->dev_ufirebirdii_stat = DEVSTAT_RDY;
    LOG_INF("UFirebirdII\tRDY");
    
    return true;
}

static bool init_trc_can0() {
    if (role_devs->dev_can0_stat == DEVSTAT_NOTINSTALLED) {
        LOG_INF("CAN0\t\tNOT INSTALLED");
        return true;
    }
    
    int ret = device_is_ready(role_devs->dev_can0);
    if (ret < 0) {
        LOG_ERR("CAN device is not ready");
        role_devs->dev_can0_stat = DEVSTAT_ERR;
        return false;
    }

    ret = can_dev_init(role_devs->dev_can0, "CAN0");
    if (ret < 0) {
        role_devs->dev_can0_stat = DEVSTAT_ERR;        
        return false;
    }

    role_devs->dev_can0_stat = DEVSTAT_RDY;
    LOG_INF("CAN0\t\tRDY");

    return true;
}

static bool init_trc_can1() {
    if (role_devs->dev_can1_stat == DEVSTAT_NOTINSTALLED) {
        LOG_INF("CAN1\t\tNOT INSTALLED");
        return true;
    }

    int ret = device_is_ready(role_devs->dev_can1);
    if (ret < 0) {
        LOG_ERR("CAN1 device is not ready");
        role_devs->dev_can1_stat = DEVSTAT_ERR;
        return false;
    }

    ret = can_dev_init(role_devs->dev_can1, "CAN1");
    if (ret < 0) {
        role_devs->dev_can1_stat = DEVSTAT_ERR;        
        return false;
    }

    role_devs->dev_can1_stat = DEVSTAT_RDY;
    LOG_INF("CAN1\t\tRDY");
    
    return true;
}

static bool init_trc_ledtach() {
    if (role_devs->dev_ledtach_stat == DEVSTAT_NOTINSTALLED) {
        LOG_INF("LEDTACH\t\tNOT INSTALLED");
        return true;
    }

    if (!device_is_ready(role_devs->dev_ledtach)) {
        LOG_ERR("LEDTACH device is not ready");
        role_devs->dev_ledtach_stat = DEVSTAT_ERR;
        return false;
    }

    const struct device * const i2s1 = DEVICE_DT_GET(DT_NODELABEL(i2s1));
    if (!device_is_ready(i2s1)) {
        LOG_ERR("LEDTACH I2S DMA is not ready");
        role_devs->dev_ledtach_stat = DEVSTAT_ERR;
        return false;
    }

    if (role_devs->dev_ledtach_chainlen < 1) {
        LOG_ERR("LEDTACH chain length prop must be nonzero");
        role_devs->dev_ledtach_stat = DEVSTAT_ERR;
        return false;
    }

    /// @TODO uhh changeme when this is fully fleshed out
    int ret = ledtach_conf(NULL);
    if (ret < 0) {
        LOG_ERR("Failed to configure LEDTACH SYS: %d", ret);
        role_devs->dev_ledtach_stat = DEVSTAT_NOT_RDY;
        return false;
    }

    ret = ledtach_init();
    if (ret < 0) {
        LOG_ERR("Failed to init LEDTACH SYS: %d", ret);
        role_devs->dev_ledtach_stat = DEVSTAT_ERR;
        return false;
    }

    role_devs->dev_ledtach_stat = DEVSTAT_RDY;
    LOG_INF("LEDTACH\t\tRDY");

    return true;
}

static bool init_trc() {
    bool rdy = true;

    if (role_devs->dev_display_stat == DEVSTAT_RDY && !device_is_ready(role_devs->gpio_blight->port)) {
        LOG_ERR("TRC Backlight GPIO Dev not ready.");
        role_devs->dev_display_stat = DEVSTAT_NOT_RDY;
        role_devs->gpio_blight_stat = DEVSTAT_ERR;
        rdy = false;
    } else 
        role_devs->gpio_blight_stat = DEVSTAT_RDY;

    rdy &= init_trc_i2s();

    rdy &= init_trc_ufirebirdii();

    rdy &= init_trc_can0();
    rdy &= init_trc_can1();

    rdy &= init_trc_ledtach();

    return rdy;
}

#endif

bool role_config()
{
    // config common
    bool success = true;

    success &= init_common();
    if (!success)
        LOG_ERR("Role init common failed.");

    dev_role role = role_get();

    switch (role)
    {
    case ROLE_FOB:
#if defined(CONFIG_DEVICE_ROLE) && (CONFIG_DEVICE_ROLE == DEF_ROLE_FOB)
        success &= init_fob();
#endif
        break;
    case ROLE_TRC:
#if defined(CONFIG_DEVICE_ROLE) && (CONFIG_DEVICE_ROLE == DEF_ROLE_TRC)
        success &= init_trc();
#endif
        break;
    case ROLE_UKN:
    default:
        LOG_ERR("Role init failed: Unknown role.");
        return false;
    }

    LOG_INF("Role %s configuration %s.", role_tostring(), success ? "complete" : "incomplete");
    return success;
}

static const char* devstat_to_str(devstat_t s) {
    switch (s) {
        case DEVSTAT_NOTINSTALLED: return "NOT INSTALLED";
        case DEVSTAT_NOT_RDY: return "NOT RDY";
        case DEVSTAT_RDY: return "RDY";
        case DEVSTAT_ERR: return "ERR";
        default: return "UNKNOWN";
    }
}

static int shell_role_status(const struct shell *shell, size_t argc, char **argv) {
    (void)shell; (void)argc; (void)argv;

    LOG_INF("--- Device status ---");
    LOG_INF("LED0\t\t%s", devstat_to_str(role_devs->gpio_led0_stat));
    LOG_INF("SW0\t\t%s", devstat_to_str(role_devs->gpio_sw0_stat));
    LOG_INF("LORA\t\t%s", devstat_to_str(role_devs->dev_lora_stat));
    LOG_INF("DISPLAY\t\t%s", devstat_to_str(role_devs->dev_display_stat));
    LOG_INF("BLIGHT\t\t%s", devstat_to_str(role_devs->gpio_blight_stat));
    LOG_INF("CAN0\t\t%s", devstat_to_str(role_devs->dev_can0_stat));
    LOG_INF("CAN1\t\t%s", devstat_to_str(role_devs->dev_can1_stat));
    LOG_INF("I2S\t\t%s", devstat_to_str(role_devs->dev_i2s_stat));
    LOG_INF("UFBII\t\t%s", devstat_to_str(role_devs->dev_ufirebirdii_stat));
    LOG_INF("SDHC\t\t%s", devstat_to_str(role_devs->dev_sdcard_stat));
    LOG_INF("LEDTACH\t\t%s", devstat_to_str(role_devs->dev_ledtach_stat));

    LOG_INF("--- Systems status ---");
    LOG_INF("SECURITY\t%s", nrvc2_security_rdy() ? "RDY" : "NOT RDY");
    LOG_INF("COMMS\t\t%s", comms_rdy() ? "RDY" : "NOT RDY");
    
#if defined(CONFIG_EN_DEV_LEDTACH)
    LOG_INF("LEDTACH\t\t%s", ledtach_rdy() ? "RDY" : "NOT RDY");
#endif
    return 0;
}


SHELL_STATIC_SUBCMD_SET_CREATE(sub_role,
    SHELL_CMD(status, NULL, "Print device status", shell_role_status),
    SHELL_SUBCMD_SET_END
);

SHELL_CMD_REGISTER(role, &sub_role, "Role utilities", NULL);
