#pragma once

#include <stdbool.h>

typedef void (*mqtt_unlock_cb_t)(void);

// Connects to the broker named in the build configuration and publishes Home Assistant
// discovery for a doorbell event and a lock. Does nothing when no broker URI is set.
// Call after Wi-Fi is up. onUnlock runs on the MQTT task when Home Assistant asks to unlock.
void mqttLinkStart(mqtt_unlock_cb_t onUnlock);

void mqttLinkPublishRing(void);
void mqttLinkPublishLock(bool unlocked);
