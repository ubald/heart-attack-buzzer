#pragma once

#include <stddef.h>

// Loads this board's HomeKit setup code ("123-45-678") and 4-character setup id from the
// factory_nvs partition, generating and storing a random pair on first boot. Call after hap_init.
// Buffers need 11 and 5 bytes.
void setupCodeLoad(char *code, size_t codeLen, char *id, size_t idLen);
