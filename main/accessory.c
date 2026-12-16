#include "accessory.h"

#include "config.h"
#include "lock.h"
#include "mqtt_link.h"
#include "setup_code.h"

#include <string.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <esp_log.h>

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
static void requestUnlock(void)
{
    if (lockPulse()) {
        setLockState(HAP_CHAR_LOCK_CURRENT_STATE_UNSECURED, HAP_CHAR_LOCK_TARGET_STATE_UNSECURED);
        mqttLinkPublishLock(true);
    }
}

/** Handles writes on the Lock Mechanism service. */
static int lockWrite(hap_write_data_t write_data[], int count, void *serv_priv, void *write_priv)
{
    int ret = HAP_SUCCESS;

    for (int i = 0; i < count; i++) {
        hap_write_data_t *write = &write_data[i];

        if (!strcmp(hap_char_get_type_uuid(write->hc), HAP_CHAR_UUID_LOCK_TARGET_STATE)) {
            ESP_LOGI(TAG, "Received Write for Lock Target State %d", write->val.i);
            if (write->val.i == HAP_CHAR_LOCK_TARGET_STATE_UNSECURED) {
                requestUnlock();
            }
            // Target is left as written; onDoorReleased moves it back to secured.
            *(write->status) = HAP_STATUS_SUCCESS;
            hap_char_update_val(write->hc, &(write->val));
        } else {
            *(write->status) = HAP_STATUS_RES_ABSENT;
            ret = HAP_FAIL;
        }
    }
    return ret;
}

static void ringHandler(void *buttonHandle, void *usrData)
{
    static TickType_t lastRing;
    static bool haveRing;
    TickType_t now = xTaskGetTickCount();
    if (haveRing && (now - lastRing) < pdMS_TO_TICKS(RING_COOLDOWN_MS)) {
        return;
    }
    haveRing = true;
    lastRing = now;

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
 * The main thread for the doorbell and lock accessory
 */
void accessory_thread_entry(void *arg) {
    ESP_LOGI(TAG, "Booting buzzer");

    // Loaded first: it also initialises NVS, which the HAP core and Wi-Fi expect.
    char setupCode[11];
    char setupId[5];
    setupCodeLoad(setupCode, sizeof(setupCode), setupId, sizeof(setupId));

    // Initialize the HAP core
    hap_init(HAP_TRANSPORT_WIFI);
    hap_register_event_handler(hapEvent);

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
        .cid = HAP_CID_VIDEO_DOORBELL,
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

        // Register the ring button
        button_config_t ringConfig = {0};
        button_gpio_config_t ringGpioConfig = {
            .gpio_num = RING_GPIO,
            .active_level = 0,
        };
        button_handle_t ringHandle = NULL;
        ESP_ERROR_CHECK(iot_button_new_gpio_device(&ringConfig, &ringGpioConfig, &ringHandle));
        // PRESS_DOWN alone: SINGLE_CLICK fires on the same edge and rang twice.
        ESP_ERROR_CHECK(iot_button_register_cb(ringHandle, BUTTON_PRESS_DOWN, NULL, ringHandler, NULL));
    }

    hap_add_accessory(accessory);

    lockInit(onDoorReleased);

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
    app_hap_setup_payload(setupCode, setupId, false, cfg.cid);

#ifdef CONFIG_HAP_MFI_ENABLE
    hap_enable_mfi_auth(HAP_MFI_AUTH_HW);
#endif
    app_wifi_init();
    hap_start();
    app_wifi_start(portMAX_DELAY);
    ESP_LOGI(TAG, "Wi-Fi up, %s", hap_get_paired_controller_count() ? "paired" : "waiting unpaired");
    mqttLinkStart(requestUnlock);
    vTaskDelete(NULL);
    return;

accessory_error:
    hap_acc_delete(accessory);
    vTaskDelete(NULL);
}
