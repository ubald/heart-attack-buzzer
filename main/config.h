#pragma once

#include "driver/gpio.h"

// ESP32-C6 BOOT button. Reset handlers hang off it; GPIO 0 is not wired to a button on this chip.
#define RESET_GPIO GPIO_NUM_9
// LTV-824 channel 1 output (call tone detector), pulled up; low while the tone is present.
#define RING_GPIO GPIO_NUM_1
// LTV-824 channel 2 LED (or the Door transistor/relay driver); high presses Door.
#define LOCK_GPIO GPIO_NUM_10
// Reserved for the phase 2 mute relay. Not configured or driven by this firmware.
#define MUTE_GPIO GPIO_NUM_2

#define RESET_NETWORK_BUTTON_TIMEOUT 3
#define RESET_TO_FACTORY_BUTTON_TIMEOUT 10

// How long Door is held pressed per unlock.
#define DOOR_PULSE_MS 1500
// A second unlock request within this window of the previous pulse's start is refused.
#define UNLOCK_REFUSE_MS 5000

// A ring starts after this long low and ends after RING_END_MS high. One event goes out per
// ring, and none within RING_COOLDOWN_MS of the previous ring's start (CONFIG_HAB_RING_COOLDOWN_S in sdkconfig.defaults).
#define RING_START_MS 50
#define RING_END_MS 3000
#define RING_COOLDOWN_MS (CONFIG_HAB_RING_COOLDOWN_S * 1000)
