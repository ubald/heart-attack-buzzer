#include "ring.h"
#include "config.h"
#include <driver/gpio.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

static const char *TAG = "Ring";

// The tick is 10 ms (CONFIG_FREERTOS_HZ=100); a shorter delay rounds to 0 ticks and the task
// would spin and starve the accessory task.
#define POLL_MS 10

static void ringTask(void *arg)
{
    ring_cb_t onRing = arg;
    bool ringing = false;
    bool haveRung = false;
    TickType_t lowSince = 0, highSince = 0, lastRing = 0;
    bool wasLow = false;

    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(POLL_MS));
        TickType_t now = xTaskGetTickCount();
        bool low = gpio_get_level(RING_GPIO) == 0;

        if (low) {
            if (!wasLow) {
                lowSince = now;
            }
            highSince = 0;
            if (!ringing && (now - lowSince) >= pdMS_TO_TICKS(RING_START_MS)) {
                ringing = true;
                // The cooldown is counted from the start of the previous ring.
                if (!haveRung || (now - lastRing) >= pdMS_TO_TICKS(RING_COOLDOWN_MS)) {
                    haveRung = true;
                    lastRing = now;
                    onRing();
                } else {
                    ESP_LOGI(TAG, "Ring inside the cooldown, no new event");
                }
            }
        } else {
            if (wasLow) {
                highSince = now;
            }
            // The call tone chatters; the ring ends only after a long quiet.
            if (ringing && (now - highSince) >= pdMS_TO_TICKS(RING_END_MS)) {
                ringing = false;
            }
        }
        wasLow = low;
    }
}

void ringStart(ring_cb_t onRing)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << RING_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&io));
    xTaskCreate(ringTask, "ring", 3072, onRing, 2, NULL);
}
