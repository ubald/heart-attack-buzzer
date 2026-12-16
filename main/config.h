#pragma once

#include "driver/gpio.h"

#define RESET_GPIO GPIO_NUM_0
#define RING_GPIO GPIO_NUM_1
#define LOCK_GPIO GPIO_NUM_10

#define RESET_NETWORK_BUTTON_TIMEOUT 3
#define RESET_TO_FACTORY_BUTTON_TIMEOUT 10
