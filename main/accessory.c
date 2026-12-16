#include "accessory.h"

#include "config.h"
#include "lock.h"
#include "mqtt_link.h"
#include "ring.h"
#include "setup_code.h"

#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <esp_wifi.h>
#include <nvs.h>

#include <hap.h>
#include <hap_apple_servs.h>
#include <hap_apple_chars.h>

#include <iot_button.h>
#include <button_gpio.h>

#include <app_wifi.h>
#include <app_hap_setup_payload.h>

// Apple-defined services use the short form; the full 128-bit form would read as a custom service.
#define HAP_SERV_UUID_DOORBELL "121"
#define HAP_CHAR_LOCK_CURRENT_STATE_UNSECURED 0
#define HAP_CHAR_LOCK_CURRENT_STATE_SECURED 1
#define HAP_CHAR_LOCK_CURRENT_STATE_JAMMED 2
#define HAP_CHAR_LOCK_CURRENT_STATE_UNKNOWN 3
#define HAP_CHAR_LOCK_TARGET_STATE_UNSECURED 0
#define HAP_CHAR_LOCK_TARGET_STATE_SECURED 1

static const char *TAG = "HAP Buzzer";

/**
 * Mandatory identify routine for the accessory.
 * In a real accessory, something like LED blink should be implemented
 * got visual identification
 */
static int identify(hap_acc_t *ha) {
    ESP_LOGI(TAG, "Accessory identified");
    return HAP_SUCCESS;
}

/**
 * @brief The network reset button callback handler.
 * Useful for testing the Wi-Fi re-configuration feature of WAC2
 */
static void reset_network_handler(void *buttonHandle, void *usrData) {
    ESP_LOGI(TAG, "Resetting network");
    hap_reset_network();
}

/**
 * @brief The factory reset button callback handler.
 */
static void reset_to_factory_handler(void *buttonHandle, void *usrData) {
    ESP_LOGI(TAG, "Resetting to factory");
    hap_reset_to_factory();
}

static hap_char_t *lockCurrent;
static hap_char_t *lockTarget;

static void setLockState(int current, int target)
{
    hap_val_t v = {.i = current};
    hap_char_update_val(lockCurrent, &v);
    v.i = target;
    hap_char_update_val(lockTarget, &v);
}

static void onDoorReleased(void)
{
    setLockState(HAP_CHAR_LOCK_CURRENT_STATE_SECURED, HAP_CHAR_LOCK_TARGET_STATE_SECURED);
    mqttLinkPublishLock(false);
}

/** Starts one Door pulse and reports it as unlocked until the pulse ends. Safe from any task. */
static bool requestUnlock(void)
{
    if (!lockPulse()) {
        return false;
    }
    setLockState(HAP_CHAR_LOCK_CURRENT_STATE_UNSECURED, HAP_CHAR_LOCK_TARGET_STATE_UNSECURED);
    mqttLinkPublishLock(true);
    return true;
}

static void requestUnlockFromMqtt(void)
{
    requestUnlock();
}

/** Handles writes on the Lock Mechanism service. */
static int lockWrite(hap_write_data_t write_data[], int count, void *serv_priv, void *write_priv)
{
    int ret = HAP_SUCCESS;

    for (int i = 0; i < count; i++) {
        hap_write_data_t *write = &write_data[i];

        if (!strcmp(hap_char_get_type_uuid(write->hc), HAP_CHAR_UUID_LOCK_TARGET_STATE)) {
            ESP_LOGI(TAG, "Received Write for Lock Target State %d", write->val.i);
            if (write->val.i == HAP_CHAR_LOCK_TARGET_STATE_UNSECURED && !requestUnlock() &&
                !lockIsPulsing()) {
                // Refused after the pulse ended: the core sends the writer no event when the
                // value does not change, so only an error stops the app waiting on Unlocking.
                *(write->status) = HAP_STATUS_RES_BUSY;
                ret = HAP_FAIL;
                continue;
            }
            // An unlock inside a running pulse is accepted as written; onDoorReleased secures it.
            *(write->status) = HAP_STATUS_SUCCESS;
            hap_char_update_val(write->hc, &(write->val));
        } else {
            *(write->status) = HAP_STATUS_RES_ABSENT;
            ret = HAP_FAIL;
        }
    }
    return ret;
}

static void ringHandler(void)
{
    hap_acc_t  *acc       = hap_get_first_acc();
    hap_serv_t *serv      = hap_acc_get_serv_by_uuid(acc, HAP_SERV_UUID_DOORBELL);
    hap_char_t *ring_char = hap_serv_get_char_by_uuid(serv, HAP_CHAR_UUID_PROGRAMMABLE_SWITCH_EVENT);
    ESP_LOGI(TAG, "Ding dong!");
    hap_val_t single_press = {.u = 0} /* HomeKit: single press */;
    if (hap_char_update_val(ring_char, &single_press) != HAP_SUCCESS) {
        ESP_LOGE(TAG, "Failed to send ring event");
    }
    mqttLinkPublishRing();
}

static void hapEvent(hap_event_t event, void *data)
{
    if (event == HAP_EVENT_CTRL_PAIRED) {
        ESP_LOGI(TAG, "Paired with a controller");
    } else if (event == HAP_EVENT_CTRL_UNPAIRED) {
        ESP_LOGI(TAG, "Controller removed");
    }
}

/**
 * Gives the board the Wi-Fi it was built with, once. After that the stored network wins, so a
 * 3 s BOOT hold (which erases it) falls through to phone provisioning instead of rejoining the
 * built-in one. The factory reset also erases the flag, which brings the built-in network back.
 */
static void seedWifi(void)
{
    if (CONFIG_HAB_WIFI_SSID[0] == '\0') {
        return;
    }
    nvs_handle_t h;
    uint8_t seeded = 0;
    if (nvs_open("hab", NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    nvs_get_u8(h, "wifi_seeded", &seeded);
    if (!seeded) {
        wifi_config_t wc = {0};
        strlcpy((char *) wc.sta.ssid, CONFIG_HAB_WIFI_SSID, sizeof(wc.sta.ssid));
        strlcpy((char *) wc.sta.password, CONFIG_HAB_WIFI_PASSWORD, sizeof(wc.sta.password));
        wc.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
        wc.sta.pmf_cfg.capable = true;
        if (esp_wifi_set_mode(WIFI_MODE_STA) == ESP_OK && esp_wifi_set_config(WIFI_IF_STA, &wc) == ESP_OK) {
            nvs_set_u8(h, "wifi_seeded", 1);
            nvs_commit(h);
            ESP_LOGI(TAG, "Stored the built-in Wi-Fi network");
        }
    }
    nvs_close(h);
}

/**
 * The main thread for the doorbell and lock accessory
 */
void accessory_thread_entry(void *arg) {
    ESP_LOGI(TAG, "Booting buzzer");

    // Initialize the HAP core
    hap_init(HAP_TRANSPORT_WIFI);
    hap_register_event_handler(hapEvent);

    char setupCode[11];
    char setupId[5];
    setupCodeLoad(setupCode, sizeof(setupCode), setupId, sizeof(setupId));

    // Initialize the mandatory parameters for the accessory which will be
    // added as the mandatory services internally.
    hap_acc_cfg_t cfg = {
        .name = "Kondo Buzzer",
        .manufacturer = "Ubald",
        .model = "Deluxe",
        .serial_num = "HAB-0001",
        .fw_rev = "0.9.0",
        .hw_rev = "1.0",
        .pv = "1.1.0",
        .identify_routine = identify,
        // Not VIDEO_DOORBELL: the Home app then waits for a camera this board does not have.
        .cid = HAP_CID_LOCK,
    };

    // Create accessory object
    hap_acc_t *accessory = hap_acc_create(&cfg);
    if (!accessory) {
        ESP_LOGE(TAG, "Failed to create accessory");
        goto accessory_error;
    }

    // Add a dummy Product Data
    uint8_t productData[] = {'E', 'S', 'P', '3', '2', 'H', 'A', 'P'};
    hap_acc_add_product_data(accessory, productData, sizeof(productData));

    // Add Wi-Fi Transport service required for HAP Spec R16
    hap_acc_add_wifi_transport_service(accessory, 0);

    {
        // Doorbell service
        hap_serv_t *service = hap_serv_create(HAP_SERV_UUID_DOORBELL);
        if (!service) {
            ESP_LOGE(TAG, "Failed to create accessory service");
            goto accessory_error;
        }

        // Doorbell button characteristic
        int ret = hap_serv_add_char(service, hap_char_programmable_switch_event_create(0));
        ret |= hap_serv_add_char(service, hap_char_name_create("Doorbell"));
        if (ret != HAP_SUCCESS) {
            ESP_LOGE(TAG, "Failed to add optional characteristics to Accessory");
            goto accessory_error;
        }
        hap_acc_add_serv(accessory, service);
    }

    {
        // Lock service
        hap_serv_t *service = hap_serv_lock_mechanism_create(
            HAP_CHAR_LOCK_CURRENT_STATE_SECURED,
            HAP_CHAR_LOCK_TARGET_STATE_SECURED
        );
        if (!service) {
            ESP_LOGE(TAG, "Failed to create lock service");
            goto accessory_error;
        }

        int ret = hap_serv_add_char(service, hap_char_name_create("Lock"));
        if (ret != HAP_SUCCESS) {
            ESP_LOGE(TAG, "Failed to add optional characteristics to Accessory");
            goto accessory_error;
        }

        hap_serv_set_write_cb(service, lockWrite);
        lockCurrent = hap_serv_get_char_by_uuid(service, HAP_CHAR_UUID_LOCK_CURRENT_STATE);
        lockTarget = hap_serv_get_char_by_uuid(service, HAP_CHAR_UUID_LOCK_TARGET_STATE);
        hap_acc_add_serv(accessory, service);
    }

    hap_add_accessory(accessory);

    lockInit(onDoorReleased);
    ringStart(ringHandler);

    // Register a common button for reset Wi-Fi network and reset to factory.
    button_config_t resetConfig = {0};
    button_gpio_config_t resetGpioConfig = {
        .gpio_num = RESET_GPIO,
        .active_level = 0,
    };
    button_handle_t resetHandle = NULL;
    ESP_ERROR_CHECK(iot_button_new_gpio_device(&resetConfig, &resetGpioConfig, &resetHandle));
    button_event_args_t resetNetworkArgs = {
        .long_press = {.press_time = RESET_NETWORK_BUTTON_TIMEOUT * 1000},
    };
    ESP_ERROR_CHECK(iot_button_register_cb(resetHandle, BUTTON_LONG_PRESS_UP, &resetNetworkArgs, reset_network_handler, NULL));
    button_event_args_t resetFactoryArgs = {
        .long_press = {.press_time = RESET_TO_FACTORY_BUTTON_TIMEOUT * 1000},
    };
    ESP_ERROR_CHECK(iot_button_register_cb(resetHandle, BUTTON_LONG_PRESS_START, &resetFactoryArgs, reset_to_factory_handler, NULL));

    hap_set_setup_code(setupCode);
    hap_set_setup_id(setupId);
    ESP_LOGI(TAG, "HomeKit setup code %s, setup id %s", setupCode, setupId);
    {
        // What the ESP BLE Provisioning app asks for after a 3 s BOOT hold (derived the way
        // app_wifi does), logged now because the board will sit where nobody can read its console.
        uint8_t mac[6];
        if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
            ESP_LOGI(TAG, "Phone Wi-Fi setup: device PROV_%02X%02X%02X, proof of possession %02x%02x%02x%02x",
                     mac[3], mac[4], mac[5], mac[2], mac[3], mac[4], mac[5]);
        }
    }
    app_hap_setup_payload(setupCode, setupId, false, cfg.cid);

#ifdef CONFIG_HAP_MFI_ENABLE
    hap_enable_mfi_auth(HAP_MFI_AUTH_HW);
#endif
    app_wifi_init();
    seedWifi();
    hap_start();
    app_wifi_start(portMAX_DELAY);
    ESP_LOGI(TAG, "Wi-Fi up, %s", hap_get_paired_controller_count() ? "paired" : "waiting unpaired");
    mqttLinkStart(requestUnlockFromMqtt);
    vTaskDelete(NULL);
    return;

accessory_error:
    hap_acc_delete(accessory);
    vTaskDelete(NULL);
}
