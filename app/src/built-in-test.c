#include "built-in-test.h"
#include "roles.h"

#include <zephyr/logging/log.h>
#include <zephyr/linker/linker-defs.h>

#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/gnss.h>
#include <zephyr/drivers/uart.h>
#include <zephyr/drivers/lora.h>
#include <zephyr/drivers/display.h>
#include <zephyr/fs/fs.h>
#include <zephyr/drivers/can.h>
#include <zephyr/shell/shell.h>
#include <zephyr/drivers/can.h>

#include <stdlib.h>

#include <drivers/ufirebirdii/ufirebirdii.h>

// #include <lvgl.h>
// #include <lvgl_input_device.h>
#include <math.h>

#include "sys/storage.h"
#include "sys/audio.h"
#include "sys/nrvc2_can.h"
#include "sys/comms.h"
#include "sys/ledtach.h"

LOG_MODULE_REGISTER(bit, LOG_LEVEL_DBG);

K_SEM_DEFINE(sw0_sem, 0, 1);

static bool sw0_ok = false;
static struct gpio_callback sw0_cb_data;
static void button_pressed(const struct device* dev, struct gpio_callback *cb, uint32_t pins) {
    if (!sw0_ok)
        LOG_INF("SW0\t\tOK");
    k_sem_give(&sw0_sem);
    sw0_ok = true;
}

static struct lora_modem_config modem_cfg = {
    .frequency = MHZ(915),
    .bandwidth = BW_500_KHZ,
    .datarate = LORA_DEFAULT_SF,
    .preamble_len = LORA_DEFAULT_PREAMBLE_LEN,
    .coding_rate = CR_4_5,
    .iq_inverted = false,
    .public_network = false,
    .tx_power = LORA_MAX_POW_DBM
};

static bool do_pong = false, listening = true;
static void lora_rx_cb(const struct device *dev, uint8_t* data, uint16_t len, int16_t rssi, int8_t snr, void* user_data) {
    LOG_INF("Lora Packet Rx: %.*s, RSSI: %d, SNR: %d", len, data, rssi, snr);
    do_pong = true;
}

bool bit_led() {
    if (role_devs->gpio_led0_stat != DEVSTAT_RDY) {
        LOG_WRN("LED0\t\tSKIP");
        return true;
    }

    int ret = gpio_pin_set_dt(role_devs->gpio_led0, true);
    if (ret == -EIO) {
        LOG_ERR("LED0 port IO err");
        role_devs->gpio_led0_stat = DEVSTAT_ERR;
        return false;
    }
    k_msleep(10);
    gpio_pin_set_dt(role_devs->gpio_led0, false);
    LOG_INF("LED0\t\tOK");
    return true;
}

#if defined(CONFIG_EN_DEV_LORA)
static int shell_bit_lora(const struct shell *shell, size_t argc, char **argv) {
    ARG_UNUSED(shell);

    if (argc == 1)
        bit_lora(false);
    else if (argc == 2 && strncmp("ping", argv[argc - 1], sizeof("ping")) == 0)
        bit_lora(true);
    else
        return 1;

    return 0;
}
#endif

bool bit_lora(bool call_resp) {
    if (role_devs->dev_lora_stat != DEVSTAT_RDY) {
        LOG_WRN("LoRa\t\tSKIP");
        return true;
    }

    int ret = comms_bit_mode(true);
    if (ret < 0) {
        LOG_ERR("cannot put comms system in BIT mode: %d", ret);
        role_devs->dev_lora_stat = DEVSTAT_ERR;
        return false;
    }

    modem_cfg.tx = true;
    char call[] = "PING";
    if (!call_resp)
        modem_cfg.tx_power = 2; // 2dbm
    else
        modem_cfg.tx_power = LORA_MAX_POW_DBM;
    
    ret = lora_config(role_devs->dev_lora, &modem_cfg);
    if (ret < 0) {
        LOG_ERR("LoRa config failed: %d", ret);
        role_devs->dev_lora_stat = DEVSTAT_ERR;
        return false;
    }

    ret = lora_send(role_devs->dev_lora, call, sizeof(call));
    if (ret < 0) {
        LOG_ERR("LoRa send failed: %d", ret);
        role_devs->dev_lora_stat = DEVSTAT_ERR;
        return false;
    }

    if (call_resp) {
        char resp[] = "PONG";
        char recv[sizeof(resp)];
        int16_t rssi;
        int8_t snr;

        ret = lora_recv(role_devs->dev_lora, recv, sizeof(recv), K_MSEC(1000), &rssi, &snr);
        if (ret < 0) {
            LOG_ERR("LoRa receive failed: %d", ret);
            role_devs->dev_lora_stat = DEVSTAT_ERR;
            return false;
        }

        LOG_INF("LoRa Pong received. RSSI: %d, SNR: %d", rssi, snr);
    }

    ret = comms_bit_mode(false);
    if (ret < 0) {
        LOG_ERR("Could not disable BIT mode in comms system: %d", ret);
        role_devs->dev_lora_stat = DEVSTAT_ERR;
        return false;
    }

    LOG_INF("LoRa\t\tOK");
    return true;
}

static bool bit_sdhc() {
    if (role_devs->dev_sdcard_stat != DEVSTAT_RDY) {
        LOG_WRN("SDHC\t\tSKIP");
        return true;
    }

    // mount, read, write, check write, unmount
    int ret = nrvc2_fs_mount();
    if (ret < 0)
        return false;

    struct fs_file_t tst_file;
    fs_file_t_init(&tst_file);
    k_msleep(100);
    const char* test_path = "/SD:/bit.txt";
    ret = fs_open(&tst_file, test_path, FS_O_CREATE | FS_O_RDWR);
    if (ret == -ENOENT) 
        LOG_WRN("SD could not open bit.txt for writing");
    else if (ret < 0) {
        LOG_ERR("SD open test failed %d", ret);
        nrvc2_fs_unmount();
        role_devs->dev_sdcard_stat = DEVSTAT_ERR;
        return false;
    }
    
    const char write_buf[11] = "SDHC\t\tOK?\n";
    ssize_t read_ret = fs_write(&tst_file, write_buf, sizeof(write_buf));
    if (read_ret < 0) {
        LOG_ERR("SD write test file failed");
        nrvc2_fs_unmount();
        role_devs->dev_sdcard_stat = DEVSTAT_ERR;
        return false;
    }

    ret = fs_close(&tst_file);
    if (ret < 0) {
        LOG_ERR("SD close written bit.txt file failed");
        nrvc2_fs_unmount();
        role_devs->dev_sdcard_stat = DEVSTAT_ERR;
        return false;
    }

    k_msleep(10);
    fs_file_t_init(&tst_file);
    ret = fs_open(&tst_file, test_path, FS_O_READ);
    if (ret < 0) {
        LOG_ERR("SD open test file for read failed %d", ret);
        nrvc2_fs_unmount();
        role_devs->dev_sdcard_stat = DEVSTAT_ERR;
        return false;
    }

    char read_buf[sizeof(write_buf)];
    read_ret = fs_read(&tst_file, read_buf, sizeof(read_buf));
    if (read_ret < 0) {
        LOG_ERR("SD read test file failed %d", read_ret);
        nrvc2_fs_unmount(); 
        role_devs->dev_sdcard_stat = DEVSTAT_ERR;
        return false;
    }

    ret = fs_close(&tst_file);
    if (ret < 0) {
        LOG_ERR("SD close read test file failed");
        nrvc2_fs_unmount();
        role_devs->dev_sdcard_stat = DEVSTAT_ERR;
        return false;
    }

    ret = strncmp(read_buf, write_buf, sizeof(read_buf));
    if (ret != 0) {
        LOG_ERR("SD read/write data mismatch");
        nrvc2_fs_unmount();
        role_devs->dev_sdcard_stat = DEVSTAT_ERR;
        return false;
    }

    // delete test file
    ret = fs_unlink(test_path);
    if (ret < 0) { 
        LOG_ERR("SD delete test file failed %d", ret);
        nrvc2_fs_unmount();
        role_devs->dev_sdcard_stat = DEVSTAT_ERR;
        return false;
    }

    k_msleep(100);
    ret = nrvc2_fs_unmount();
    if (ret < 0) 
        return false;

    LOG_INF("SDHC\t\tOK");
    return true;
}

#if defined(CONFIG_DEVICE_ROLE) && (CONFIG_DEVICE_ROLE == DEF_ROLE_TRC)
static bool bit_display_st7735(bool wait_sw0) {
    if (role_devs->dev_display_stat != DEVSTAT_RDY) {
        LOG_WRN("Display\t\tSKIP");
        return true;
    }

    int width = DT_PROP(DT_CHOSEN(zephyr_display), width);
    int height = DT_PROP(DT_CHOSEN(zephyr_display), height);
    
    struct display_capabilities capabilities;
    display_get_capabilities(role_devs->dev_display, &capabilities);

    struct display_buffer_descriptor fbuf_descr = {
        .width = 1,
        .height = 1,
        .pitch = 1
    };

    if (ROLE_IS_TRC) {
        gpio_pin_set_dt(role_devs->gpio_blight, true);
        fbuf_descr.buf_size = sizeof(uint16_t);
    } else 
        fbuf_descr.buf_size = sizeof(uint8_t);

    bool second = false;
    do {
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                bool off = (x + y) % 2 == 0;
                off = second ? off : !off;

                // compute pixel color bit
                #if defined(CONFIG_DEVICE_ROLE) && (CONFIG_DEVICE_ROLE == DEF_ROLE_FOB)
                const uint8_t pixel = off ? 0x00 : 0xFF; 
                #else
                const uint16_t pixel = off ? 0x0000 : 0xFFFF;
                #endif

                // set pixel
                int ret = display_write(role_devs->dev_display, x, y, &fbuf_descr, &pixel);

                if (ret < 0) {
                    LOG_ERR("Display write failed: %d", ret);

                    if (ROLE_IS_TRC)
                        gpio_pin_set_dt(role_devs->gpio_blight, false);
                    
                    role_devs->dev_display_stat = DEVSTAT_ERR;
                    return false;
                }
            }
        }
        
        if (wait_sw0) 
            k_sem_take(&sw0_sem, K_FOREVER);
        else
            k_msleep(1000);

        // clear display now 
        display_blanking_on(role_devs->dev_display);
        display_blanking_off(role_devs->dev_display);

    } while ((second = !second));

    if (ROLE_IS_TRC)
        gpio_pin_set_dt(role_devs->gpio_blight, false);

    LOG_INF("Display\t\tOK");
    return true;
}

static bool bit_i2s() {
    if (role_devs->dev_i2s_stat != DEVSTAT_RDY) {
        LOG_WRN("I2S\t\tSKIP");
        return true;
    }

    if (role_devs->dev_sdcard_stat != DEVSTAT_RDY) {
        LOG_INF("I2S BIT SDHC NOT INSTALLED");
        LOG_WRN("I2S\t\tSKIP");
        return true;
    }

    int ret = nrvc2_fs_mount();
    if (ret < 0) 
        return false;
    

    ret = audio_play_file_blocking(NRVC2_STORAGE_MP"/bit.wav", K_MSEC(250));
    if (ret < 0) {
        LOG_ERR("I2S\t\tFAIL (%d)", ret);
        return false;
    }

    nrvc2_fs_unmount();

    LOG_INF("I2S\t\tOK");
    return true;
}

static bool bit_ufirebirdii() {
    // get fix from uc6580
    if (role_devs->dev_ufirebirdii_stat != DEVSTAT_RDY) {
        LOG_WRN("UFirebird II\tSKIP");
        return true;
    }

    struct ufirebirdii_fix fix;
    int ret = ufirebirdii_get_fix(role_devs->dev_ufirebirdii, &fix);

    if (ret == -EAGAIN) {
        LOG_WRN("UFirebird II fix not ready");
        return true;
    } // at this time ufirebirdii_get_fix only errors with -EAGAIN

    if (!fix.valid) {
        LOG_ERR("UFirebird II fix invalid");
        // role_devs->dev_ufirebirdii_stat = DEVSTAT_ERR;
        return true; // dont fail bc bad fix != broken device
    }

    LOG_INF("UFirebird II\tOK\r\n\t\t\tLatitude: %d°%lf' %c\r\n\t\t\tLongitude: %d°%lf' %c\r\n\t\t\tAltitude: %lf M\r\n\t\t\tSatellites: %d\r\n\t\t\tHDOP: %lf\r\n\t\t\tFix Validity: %d", 
        fix.latitude.deg, fix.latitude.min, fix.latitude.dir,
        fix.longitude.deg, fix.longitude.min, fix.longitude.dir,
        fix.altitude,
        fix.satellites,
        fix.hdop,
        fix.validity
    );

    return true;
}

static int shell_bit_ufirebirdii(const struct shell *shell, size_t argc, char **argv) {
    (void)shell;
    (void)argc;
    (void)argv;

    return bit_ufirebirdii() ? 0 : -1;
}

static bool bit_ledtach() {
    if (role_devs->dev_ledtach_stat != DEVSTAT_RDY) {
        LOG_WRN("LEDTACH\t\tSKIP");
        return true;
    }

    int ret;

    const struct led_rgb colors[] = { RGB(84, 215, 255), RGB(245, 145, 5), RGB(255, 7, 14), RGB(233, 194, 255) };
    for (int i = 0; i < role_devs->dev_ledtach_chainlen; i++) {
        struct led_rgb color = colors[(3 * i) / role_devs->dev_ledtach_chainlen];

        for (int j = 0; j < i; j++) {
            ret = ledtach_pix_set(j, color);
            if (ret < 0) {
                LOG_ERR("Error setting LEDTACH pixel: %d", ret);
                role_devs->dev_ledtach_stat = DEVSTAT_ERR;
                return false;
            }
        }

        ret = ledtach_flush();
        if (ret < 0) {
            LOG_ERR("Could not flush LEDTACH buffer: %d", ret);
            role_devs->dev_ledtach_stat = DEVSTAT_ERR;
            return false;
        }

        k_msleep(37);
    }

    // tests done, stunt on it
    for (int m = 0; m < 3; m++) {
        for (int i = 0; i < role_devs->dev_ledtach_chainlen; i++)
            ledtach_pix_set(i, colors[3]);
        ledtach_flush();
        k_msleep(50);

        for (int i = 0; i < role_devs->dev_ledtach_chainlen; i++)
            ledtach_pix_set(i, colors[2]);
        ledtach_flush();
        k_msleep(50);
    }
    
    struct led_rgb black = RGB(0, 0, 0);
    for (int i = role_devs->dev_ledtach_chainlen; i >= 0; i--) {
        struct led_rgb color = colors[(3 * i) / role_devs->dev_ledtach_chainlen];

        for (int j = i; j >= 0; j--)
            ledtach_pix_set(j, color);

        for (int j = i; j < role_devs->dev_ledtach_chainlen; j++)
            ledtach_pix_set(i, black);

        ledtach_flush();
        k_msleep(37);
    }
    
    LOG_INF("LEDTACH\t\tOK");
    return true;
}

static int shell_bit_ledtach(const struct shell* shell, size_t argc, char** argv) {
    (void)shell;
    (void)argc;
    (void)argv;

    return bit_ledtach() ? 0 : -1;
}

#if defined(CONFIG_CAN) && (defined(CONFIG_EN_DEV_CAN0) || defined(CONFIG_EN_DEV_CAN1))

enum bit_can_node {
    BIT_CAN_NODE_CAN0,
    BIT_CAN_NODE_CAN1
};

static bool bit_can_basic(enum bit_can_node node) {
    const struct device *can_dev = node == 0 ? role_devs->dev_can0 : role_devs->dev_can1;
    devstat_t can_dev_state = node == 0 ? role_devs->dev_can0_stat : role_devs->dev_can1_stat;

    if (can_dev_state != DEVSTAT_RDY) {
        LOG_WRN("CAN%c\t\tSKIP", node + '0');
        return true;
    } 
    
    enum can_state can_state = get_can_state(can_dev);
    if (can_state != CAN_STATE_ERROR_ACTIVE) {
        LOG_ERR("CAN%c invalid state: %s", node + '0', can_state_tostr(can_state));
        if (node == 0)
            role_devs->dev_can0_stat = DEVSTAT_ERR;
        else
            role_devs->dev_can1_stat = DEVSTAT_ERR;
    }

    LOG_INF("CAN%c\t\tOK", node + '0');
    return true;
}

#if defined(CONFIG_EN_DEV_CAN0) && defined(CONFIG_EN_DEV_CAN1)

enum can_bit_mode {
    CAN_BIT_MODE_CONNECTED, // send frame to and from can0 <-> can1 if they are connected for testing
    CAN_BIT_MODE_TALKER, // WIP. Send a frame out of can0 and can1, and check their state
};

static volatile bool bit_can0_tx_ok_flag = false;
static volatile bool bit_can1_tx_ok_flag = false;
K_SEM_DEFINE(bit_can_tx_sem, 0, 1);
void bit_can_tx_cb(const struct device* dev, int error, void *user_data) {
    ARG_UNUSED(dev);
    enum bit_can_node sender = (enum bit_can_node)user_data;

    if (error < 0)
        return;

    if (sender == BIT_CAN_NODE_CAN0)
        bit_can0_tx_ok_flag = true;
    else
        bit_can1_tx_ok_flag = true;

    k_sem_give(&bit_can_tx_sem);
}

static const uint8_t bit_can_sample_frame_data[8] = { 'C', 'A', 'N', '0', 'C', 'A', 'N', '1' };
static volatile bool bit_can0_rx_ok_flag = false;
static volatile bool bit_can1_rx_ok_flag = false;
K_SEM_DEFINE(bit_can_rx_sem, 0, 1);
void bit_can_rx_cb(const struct device* dev, struct can_frame *frame, void* user_data) {
    enum bit_can_node receiver = (enum bit_can_node)user_data;

    bool ok = frame->dlc == 8;
    for (int i = 0; i < sizeof(bit_can_sample_frame_data) && ok; i++)
        ok = frame->data[i] == bit_can_sample_frame_data[i];

    if (!ok)
        return;
    else
        if (receiver == BIT_CAN_NODE_CAN0)
            bit_can0_rx_ok_flag = true;
        else
            bit_can1_rx_ok_flag = true;

    k_sem_give(&bit_can_rx_sem);
}

static void bit_can_reset_state() {
    bit_can0_rx_ok_flag = false;
    bit_can0_tx_ok_flag = false;            
    bit_can1_rx_ok_flag = false;
    bit_can1_tx_ok_flag = false;
}

static bool bit_can(enum can_bit_mode mode) {
    // TODO: separate into individual tests. for now i dont care
    if (role_devs->dev_can0_stat != DEVSTAT_RDY || role_devs->dev_can1_stat != DEVSTAT_RDY) {
        LOG_WRN("CAN0\t\tSKIP");
        LOG_WRN("CAN1\t\tSKIP");
        return true;
    }
    
    switch (mode) {
        case CAN_BIT_MODE_CONNECTED: 
            bit_can_reset_state();

            // send frame from can0 to can1, then can1 to can0, check if received correctly
            uint32_t test_can_id = 0x123;

            struct can_frame test_frame = {
                .id = test_can_id,
                .dlc = 8,
            };
            memcpy(test_frame.data, bit_can_sample_frame_data, sizeof(bit_can_sample_frame_data));

            // install a filter onto can1
            const struct can_filter can_filter_dont_care = {
                .id = test_can_id,
                .mask = 0,
                .flags = 0
            };

            int ret = can_add_rx_filter(role_devs->dev_can1, bit_can_rx_cb, (void*)BIT_CAN_NODE_CAN1, &can_filter_dont_care);
            if (ret < 0) {
                LOG_ERR("Could not add filter to CAN1: %d", ret);
                role_devs->dev_can1_stat = DEVSTAT_ERR;
                return false;
            }
            int rx_filter_id = ret;

            // send on can0
            ret = can_send(role_devs->dev_can0, &test_frame, K_MSEC(100), bit_can_tx_cb, (void*)BIT_CAN_NODE_CAN0);
            if (ret < 0) {
                LOG_ERR("CAN send failed on CAN0: %d", ret);
                role_devs->dev_can0_stat = DEVSTAT_ERR;
                can_remove_rx_filter(role_devs->dev_can1, rx_filter_id);
                return false;
            }

            ret = k_sem_take(&bit_can_tx_sem, K_MSEC(250));

            if (!bit_can0_tx_ok_flag) {
                if (ret == -EAGAIN) 
                    LOG_ERR("Timed out waiting for CAN0 to transmit");
                else
                    LOG_ERR("CAN frame was not transmitted successfully from CAN0");
                
                role_devs->dev_can0_stat = DEVSTAT_ERR;
                can_remove_rx_filter(role_devs->dev_can1, rx_filter_id);
                return false;
            }

            ret = k_sem_take(&bit_can_rx_sem, K_MSEC(250));

            if (!bit_can1_rx_ok_flag) {
                if (ret == -EAGAIN) 
                    LOG_ERR("Timed out waiting for CAN1 to receive");
                else
                    LOG_ERR("CAN frame was not received successfully on CAN1");
                
                role_devs->dev_can1_stat = DEVSTAT_ERR;
                can_remove_rx_filter(role_devs->dev_can1, rx_filter_id);
                return false;
            }

            can_remove_rx_filter(role_devs->dev_can1, rx_filter_id);

            k_msleep(10);

            // reverse
            bit_can_reset_state();

            ret = can_add_rx_filter(role_devs->dev_can0, bit_can_rx_cb, (void*)BIT_CAN_NODE_CAN0, &can_filter_dont_care);
            if (ret < 0) {
                LOG_ERR("Could not add filter to CAN0: %d", ret);
                role_devs->dev_can0_stat = DEVSTAT_ERR;
                return false;
            }
            rx_filter_id = ret;

            // send on can1
            ret = can_send(role_devs->dev_can1, &test_frame, K_MSEC(100), bit_can_tx_cb, (void*)BIT_CAN_NODE_CAN1);
            if (ret < 0) {
                LOG_ERR("CAN send failed on CAN1: %d", ret);
                role_devs->dev_can1_stat = DEVSTAT_ERR;
                can_remove_rx_filter(role_devs->dev_can0, rx_filter_id);
                return false;
            }

            ret = k_sem_take(&bit_can_tx_sem, K_MSEC(250));

            if (!bit_can1_tx_ok_flag) {
                if (ret == -EAGAIN) 
                    LOG_ERR("Timed out waiting for CAN1 to transmit");
                else
                    LOG_ERR("CAN frame was not transmitted successfully from CAN1");
                
                role_devs->dev_can1_stat = DEVSTAT_ERR;
                can_remove_rx_filter(role_devs->dev_can0, rx_filter_id);
                return false;
            }

            ret = k_sem_take(&bit_can_rx_sem, K_MSEC(250));

            if (!bit_can0_rx_ok_flag) {
                if (ret == -EAGAIN)
                    LOG_ERR("Timed out waiting for CAN0 to receive");
                else
                    LOG_ERR("CAN frame was not received successfully on CAN0");

                role_devs->dev_can0_stat = DEVSTAT_ERR;
                can_remove_rx_filter(role_devs->dev_can0, rx_filter_id);
                return false;
            }

            can_remove_rx_filter(role_devs->dev_can0, rx_filter_id);

            LOG_INF("CAN0\t\tOK");
            LOG_INF("CAN1\t\tOK");

            return true;
        case CAN_BIT_MODE_TALKER: 
            // TODO: will do this eventually,. I just want basic functionality rn
            break;
        default:
            LOG_ERR("Invalid CAN BIT mode");
            return false;
    }

    return false;
}

static int shell_bit_can_connected(const struct shell *shell, size_t argc, char **argv) {
    (void)shell;
    (void)argc;
    (void)argv;

    // this BIT could get CAN0 and CAN1 out of error state if it passes
    if (role_devs->dev_can0_stat != DEVSTAT_NOTINSTALLED)
        role_devs->dev_can0_stat = DEVSTAT_RDY;
    if (role_devs->dev_can0_stat != DEVSTAT_NOTINSTALLED)
        role_devs->dev_can0_stat = DEVSTAT_RDY;

    /// TODO: Add reset func to nrvc2_can to put nodes back in erorr_active before calling connected bit

    return bit_can(CAN_BIT_MODE_CONNECTED) ? 0 : -1;
}

static int shell_bit_can_talker(const struct shell *shell, size_t argc, char **argv) {
    (void)shell;
    (void)argc;
    (void)argv;

    return bit_can(CAN_BIT_MODE_TALKER) ? 0 : -1;
}

#endif // CAN0 AND CAN1 enabled

static int shell_bit_can_basic(const struct shell *shell, size_t argc, char **argv) {
    (void)shell;
    if (argc != 2)
        return -EINVAL;

    char* endptr;
    int devno = (int)strtol(argv[1], &endptr, 10);
    if (endptr == argv[1])
        return -EINVAL;

    return bit_can_basic(devno) ? 0 : -1;
}

#endif // CAN enabled and at least one can module is installed

#endif // Device role TRC

#if defined(CONFIG_DEVICE_ROLE) && (CONFIG_DEVICE_ROLE == DEF_ROLE_FOB)
static bool bit_display_ssd1306(bool wait_sw0) {
    if (role_devs->dev_display_stat != DEVSTAT_RDY) {
        LOG_WRN("Display\t\tSKIP");
        return true;
    }

    // query display for width and height
    struct display_capabilities capabilities;
    display_get_capabilities(role_devs->dev_display, &capabilities);
    int width = capabilities.x_resolution;
    int height = capabilities.y_resolution;

    const char PAT_A = 0b10101010, PAT_B = 0b1010101;
    
    // each byte is 8 vertical bits on display
    char fbuf[width * height / 8];

    struct display_buffer_descriptor fbuf_descr = {
        .width = width,
        .height = 8,
        .pitch = width, 
        .buf_size = sizeof(fbuf),
        .frame_incomplete = true
    };

    for (int i = 0; i < sizeof(fbuf); i++) 
        fbuf[i] = i % 2 ? PAT_A : PAT_B;

    int cnt = 0; 
    do {
        for (int i = 0; i < sizeof(fbuf); i++) 
            fbuf[i] = cnt != 2 ? ~fbuf[i] : 0x0;

        for (int i = 0; i < height; i += 8) {
            fbuf_descr.frame_incomplete = (height - 8) == i ? false : true;
            int ret = display_write(role_devs->dev_display, 0, i, &fbuf_descr, fbuf);

            if (ret < 0) {
                LOG_ERR("Display write failed: %d", ret);
                role_devs->dev_display_stat = DEVSTAT_ERR;
                return false;
            }
        }

        display_blanking_off(role_devs->dev_display);

        if (cnt >= 2) {
            display_blanking_on(role_devs->dev_display);
            break;
        } else if (!wait_sw0)
            k_msleep(1000);
        else 
            k_sem_take(&sw0_sem, K_FOREVER);

        cnt++;
    } while (true);

    LOG_INF("Display\t\tOK");
    return true;
}
#endif

bool bit_display(bool wait_sw0) {
#if defined(CONFIG_DEVICE_ROLE) && (CONFIG_DEVICE_ROLE == DEF_ROLE_FOB)
    return bit_display_ssd1306(wait_sw0);
#elif defined(CONFIG_DEVICE_ROLE) && (CONFIG_DEVICE_ROLE == DEF_ROLE_TRC)
    return bit_display_st7735(wait_sw0);
#endif
    return false;
}

bool bit_role_specific_basic() {
    bool ok = true;
#if defined(CONFIG_DEVICE_ROLE) && (CONFIG_DEVICE_ROLE == DEF_ROLE_FOB)
#elif defined(CONFIG_DEVICE_ROLE) && (CONFIG_DEVICE_ROLE == DEF_ROLE_TRC)
    
    ok &= bit_i2s();

    ok &= bit_ufirebirdii();

    ok &= bit_ledtach();

#if defined(CONFIG_CAN)
#if defined(CONFIG_EN_DEV_CAN0)
    ok &= bit_can_basic(BIT_CAN_NODE_CAN0);
#endif // CAN0 defined
#if defined(CONFIG_EN_DEV_CAN1)
    ok &= bit_can_basic(BIT_CAN_NODE_CAN1);
#endif // CAN1 defined
#endif // device defined CAN0 or CAN1

#endif
    
    return ok;
}

bool bit_basic() {
    // run bit on:
    // led
    // display
    // lora
    // 
    // trc specific:
    // CAN
    // sdcard
    // gps (later)

    bool ok = true;

    const char *HASHES = "################################";

    printk("%s\n", HASHES);
    printk("#      HYUNDAI-REMOTE BIT      #\n");
    printk("# Board: %-21s #\n", CONFIG_BOARD);
    printk("# Role: %-22s #\n", role_tostring());
    printk("%s\n", HASHES);

    if (role_devs->gpio_sw0_stat != DEVSTAT_RDY) 
        LOG_WRN("SW0\t\tSKIP");
    else if (role_devs->gpio_sw0->port) {
        gpio_init_callback(&sw0_cb_data, button_pressed, BIT(role_devs->gpio_sw0->pin));
        int ret = gpio_add_callback(role_devs->gpio_sw0->port, &sw0_cb_data);
        if (ret < 0) {
            LOG_ERR("Failed to register SW0 callback: %d\n", ret);
            role_devs->gpio_sw0_stat = DEVSTAT_ERR;
            ok = false;
        }
    }

    ok &= bit_led();

    ok &= bit_lora(false);
    
    ok &= bit_display(false);

    ok &= bit_sdhc();

    // device specific BIT
    ok &= bit_role_specific_basic();

    if (!ok) 
        LOG_ERR("BIT errors have occured");
    
    stop_bit();
    LOG_INF("BIT %s complete.", role_tostring());

    return ok;
}

void run_bit() {
    const char *HASHES = "################################";

    printk("%s\n", HASHES);
    printk("#      HYUNDAI-REMOTE BIT      #\n");
    printk("# Board: %-21s #\n", CONFIG_BOARD);
    printk("# Role: %-22s #\n", role_tostring());
    printk("%s\n", HASHES);

    int ret;

    if (role_devs->gpio_sw0->port) {
        static struct gpio_callback sw0_cb_data;
        gpio_init_callback(&sw0_cb_data, button_pressed, BIT(role_devs->gpio_sw0->pin));
        ret = gpio_add_callback(role_devs->gpio_sw0->port, &sw0_cb_data);
        if (ret < 0) 
            printk("Failed to register SW0 callback: %d\n", ret);
    }

    if (role_devs->dev_lora) do {
                if (!device_is_ready(role_devs->dev_lora)) 
                    printk("Lora device is not ready\n");
        
                modem_cfg.tx = (role_get() == ROLE_FOB);

                ret = lora_config(role_devs->dev_lora, &modem_cfg);
                if (ret < 0) {
                    printk("Lora config failed: %d\n", ret);
                    break;
                }
                
                if (role_devs->dev_lora && role_get() == ROLE_TRC) {
                    ret = lora_recv_async(role_devs->dev_lora, lora_rx_cb, NULL);
                    if (ret < 0) {
                        printk("LoRa callback register failed: %d\n", ret);
                        break;
                    }
                    listening = true;
                    printk("Lora OK\n");
                }
            } while (false);

    
    // use graphics library to BIT screen
    if (role_devs->dev_display) do {
                if (!device_is_ready(role_devs->dev_display)) {
                    printk("Display device not ready\n");
                    break;
                }

                display_blanking_off(role_devs->dev_display);

                if (ROLE_IS_TRC) 
                    gpio_pin_set_dt(role_devs->gpio_blight, true);

                printk("Display OK\n");

                // display role on screen
                // lv_obj_t *role_label = lv_label_create(lv_screen_active());
                // char role_label_str[11]; 
                // snprintf(role_label_str, sizeof(role_label_str), "Role: %s", role_get() == ROLE_FOB ? "FOB" : "TRC");
                // lv_label_set_text(role_label, role_label_str);
                // lv_obj_align(role_label, LV_ALIGN_CENTER, 0, 0);
                // lv_timer_handler(); // writes fb to screen?
            } while (false);

    // static bool state = true;

    for (;;) {
        /*int ret = */gpio_pin_toggle_dt(role_devs->gpio_led0);
        // int read_state = gpio_pin_get_dt(&led);
        // printk("Hello World! %s\tState: %s\tRead State: %s\t", CONFIG_BOARD, state ? "ON " : "OFF", read_state == GPIO_OUTPUT_HIGH ? "HI" : "LO");
        // printk("%s%d\n\n", ret == 0 ? "    OK: " : "NOT OK: ", ret);

        // state = !state;
        if (sw0_ok && role_devs->gpio_sw0->port) {
            sw0_ok = false;
            // display sw0 pressed on display here eventually

            if (role_devs->dev_lora && role_get() == ROLE_FOB) {
                // send ping
                char data[] = "PING";
                printk("Pinging TRC...\n");
                ret = lora_send(role_devs->dev_display, data, sizeof(data));
                if (ret < 0) {
                    printk("Lora send failed: %d\n", ret);
                }

                // listen for pong
                int16_t rssi;
                uint8_t snr;
                ret = lora_recv(role_devs->dev_display, data, sizeof(data), K_MSEC(10000), &rssi, &snr);
                if (ret < 0) {
                    printk("Lora recv failed: %d\n", ret);
                } else {
                    printk("PONG received: %s, RSSI: %d, SNR: %d\n", data, rssi, snr);
                    // display pong on display here eventually
                }
            }
        }

        if (role_devs->dev_display && do_pong) do {
                printk("Pinged, ponging...\n");

                // stop rx
                lora_recv_async(role_devs->dev_lora, NULL, NULL);
                listening = false;
                
                modem_cfg.tx = true; 
                int ret = lora_config(role_devs->dev_lora, &modem_cfg);
                if (ret < 0) {
                    printk("Lora rx cb: Set Lora cfg TX failed: %d\n", ret);
                    break;
                }

                ret = lora_send(role_devs->dev_lora, "PONG", 4);
                if (ret < 0) {
                    printk("Lora send failed: %d\n", ret);
                    break;
                } else 
                    printk("PONG sent successfully.\n");

                k_msleep(100);
                modem_cfg.tx = false; 
                ret = lora_config(role_devs->dev_lora, &modem_cfg);
                if (ret < 0) 
                    printk("Lora rx cb: Set Lora cfg RX failed: %d\n", ret);
                
                do_pong = false;
            } while (do_pong);

        if (!do_pong && !listening) {
            lora_recv_async(role_devs->dev_display, lora_rx_cb, NULL);
            listening = true;
        }

        k_msleep(500);
    }
}

void stop_bit() {
    gpio_remove_callback(role_devs->gpio_sw0->port, &sw0_cb_data);
    k_sem_reset(&sw0_sem);
}

// TODO: make it so that sub options are enabled-device aware. For now, just assume both CAN devs must be enabled
#if defined(CONFIG_CAN) && (defined(CONFIG_EN_DEV_CAN0) || defined(CONFIG_EN_DEV_CAN1))
SHELL_STATIC_SUBCMD_SET_CREATE(sub_bit_can,
    SHELL_CMD(basic, NULL, "Run basic CAN BIT (check device state)", shell_bit_can_basic),
#if defined(CONFIG_EN_DEV_CAN0) && defined(CONFIG_EN_DEV_CAN1)
    SHELL_CMD(connected, NULL, "Run connected CAN BIT (test CAN0 <-> CAN1 communication if connected)", shell_bit_can_connected),
    SHELL_CMD(talker, NULL, "Run CAN talker BIT (send frames on CAN0 and CAN1, check their state)", shell_bit_can_talker),
#endif
    SHELL_SUBCMD_SET_END
);
#endif // CAN BUT Submenu

SHELL_STATIC_SUBCMD_SET_CREATE(sub_bit, 
#if defined(CONFIG_DEVICE_ROLE) && (CONFIG_DEVICE_ROLE == DEF_ROLE_TRC)

#if defined(CONFIG_UFIREBIRDII) && DT_NODE_EXISTS(DT_ALIAS(ufirebirdii))
    SHELL_CMD(ufirebirdii, NULL, "Run UFirebird II BIT", shell_bit_ufirebirdii),
#endif // UFirebirdII

#if defined(CONFIG_CAN) && (defined(CONFIG_EN_DEV_CAN0) || defined(CONFIG_EN_DEV_CAN1))
    // can bit submenu
    SHELL_CMD(can, &sub_bit_can, "Run CAN BIT on specific modes", NULL),
#endif // CAN and can dev enabled

#endif // TRC

#if defined(CONFIG_LORA) && defined(CONFIG_EN_DEV_LORA)
    SHELL_CMD(lora, NULL, "Run basic BIT (transmits low power small packet). Runs TX only by default. Use \"bit lora ping\" to test TX and RX.", shell_bit_lora),
#endif // LORA BIT Submenu

#if defined(CONFIG_LED_STRIP) && defined(CONFIG_EN_DEV_LEDTACH)
    SHELL_CMD(ledtach, NULL, "Run led tachometer test.", shell_bit_ledtach),
#endif // LEDTACH BIT Submenu

    SHELL_SUBCMD_SET_END
);

SHELL_CMD_REGISTER(bit, &sub_bit, "Run built-in-test on specific components", NULL);