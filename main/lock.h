#pragma once

#include <stdbool.h>

typedef void (*lock_done_cb_t)(void);

// Configures the Door output low. done is called from the esp_timer task when a pulse ends.
void lockInit(lock_done_cb_t done);

// Starts a Door pulse of DOOR_PULSE_MS and returns at once. Returns false, doing nothing,
// when a pulse is already running.
bool lockPulse(void);

bool lockIsPulsing(void);
