#include "lock.h"
#include "config.h"
#include <driver/gpio.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static const char *TAG = "Lock";

static esp_timer_handle_t pulseTimer;
static lock_done_cb_t doneCb;
static volatile bool pulsing;
static bool haveStarted;
static TickType_t lastStart;
// HomeKit and MQTT tasks both call lockPulse; the guard makes check-and-claim one step.
static portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;

static void pulseEnd(void *arg)
{
    gpio_set_level(LOCK_GPIO, 0);
    pulsing = false;
    ESP_LOGI(TAG, "Door released");
    if (doneCb) {
        doneCb();
    }
}

void lockInit(lock_done_cb_t done)
{
    ESP_LOGI(TAG, "Initializing lock.");
    doneCb = done;

    gpio_config_t io_conf = {
        .pin_bit_mask = 1ULL << LOCK_GPIO,
        .mode = GPIO_MODE_OUTPUT,
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));
    gpio_set_level(LOCK_GPIO, 0);

    const esp_timer_create_args_t args = {
        .callback = pulseEnd,
        .name = "door_pulse",
    };
    ESP_ERROR_CHECK(esp_timer_create(&args, &pulseTimer));
}

bool lockPulse(void)
{
    TickType_t now = xTaskGetTickCount();
    bool refused;
    taskENTER_CRITICAL(&guard);
    refused = haveStarted && (now - lastStart) < pdMS_TO_TICKS(UNLOCK_REFUSE_MS);
    if (!refused) {
        haveStarted = true;
        lastStart = now;
        pulsing = true;
    }
    taskEXIT_CRITICAL(&guard);
    if (refused) {
        ESP_LOGW(TAG, "Unlock refused, last pulse started under %d ms ago", UNLOCK_REFUSE_MS);
        return false;
    }

    ESP_LOGI(TAG, "Pressing Door for %d ms", DOOR_PULSE_MS);
    gpio_set_level(LOCK_GPIO, 1);
    if (esp_timer_start_once(pulseTimer, (uint64_t) DOOR_PULSE_MS * 1000) != ESP_OK) {
        // Never leave Door held with no timer to release it.
        ESP_LOGE(TAG, "Could not start the release timer, releasing Door");
        gpio_set_level(LOCK_GPIO, 0);
        pulsing = false;
        return false;
    }
    return true;
}

bool lockIsPulsing(void)
{
    return pulsing;
}
