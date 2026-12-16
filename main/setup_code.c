#include "setup_code.h"

#include <stdio.h>
#include <string.h>
#include <esp_log.h>
#include <esp_random.h>
#include <nvs.h>
#include <nvs_flash.h>

static const char *TAG = "SetupCode";
static const char *NS = "hab";
// The factory reset erases the runtime nvs partition but leaves this one, so the code printed
// on the pairing QR survives it. hap_init has already initialised the partition.
static const char *PART = "factory_nvs";

// HomeKit rejects these codes as too easy to guess.
static const char *const BANNED[] = {
    "00000000", "11111111", "22222222", "33333333", "44444444", "55555555",
    "66666666", "77777777", "88888888", "99999999", "12345678", "87654321",
};

static bool banned(const char *digits)
{
    for (size_t i = 0; i < sizeof(BANNED) / sizeof(BANNED[0]); i++) {
        if (!strcmp(digits, BANNED[i])) {
            return true;
        }
    }
    return false;
}

static void generate(char *code, char *id)
{
    char digits[9];
    do {
        snprintf(digits, sizeof(digits), "%08lu", (unsigned long) (esp_random() % 100000000UL));
    } while (banned(digits));
    snprintf(code, 11, "%.3s-%.2s-%.3s", digits, digits + 3, digits + 5);

    static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ0123456789";
    for (int i = 0; i < 4; i++) {
        id[i] = alphabet[esp_random() % (sizeof(alphabet) - 1)];
    }
    id[4] = '\0';
}

void setupCodeLoad(char *code, size_t codeLen, char *id, size_t idLen)
{
    char storedCode[11] = {0};
    char storedId[5] = {0};

    nvs_handle_t h;
    ESP_ERROR_CHECK(nvs_open_from_partition(PART, NS, NVS_READWRITE, &h));
    size_t codeSize = sizeof(storedCode);
    size_t idSize = sizeof(storedId);
    if (nvs_get_str(h, "code", storedCode, &codeSize) != ESP_OK ||
        nvs_get_str(h, "id", storedId, &idSize) != ESP_OK) {
        generate(storedCode, storedId);
        ESP_ERROR_CHECK(nvs_set_str(h, "code", storedCode));
        ESP_ERROR_CHECK(nvs_set_str(h, "id", storedId));
        ESP_ERROR_CHECK(nvs_commit(h));
        ESP_LOGI(TAG, "Generated a new setup code for this board");
    }
    nvs_close(h);

    snprintf(code, codeLen, "%s", storedCode);
    snprintf(id, idLen, "%s", storedId);
}
