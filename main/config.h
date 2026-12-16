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
// A call tone can chatter; a ring within this window of the previous one is the same call.
#define RING_COOLDOWN_MS 5000
