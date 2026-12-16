#include "lock.h"
#include "config.h"
#include <driver/gpio.h>
#include <esp_log.h>
#include <esp_timer.h>

static const char *TAG = "Lock";

static esp_timer_handle_t pulseTimer;
static lock_done_cb_t doneCb;
static volatile bool pulsing;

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
    if (pulsing) {
        ESP_LOGW(TAG, "Door pulse already running, ignoring request");
        return false;
    }
    pulsing = true;
    ESP_LOGI(TAG, "Pressing Door for %d ms", DOOR_PULSE_MS);
    gpio_set_level(LOCK_GPIO, 1);
    ESP_ERROR_CHECK(esp_timer_start_once(pulseTimer, (uint64_t) DOOR_PULSE_MS * 1000));
    return true;
}

bool lockIsPulsing(void)
{
    return pulsing;
}
