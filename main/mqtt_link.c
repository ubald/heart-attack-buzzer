#include "mqtt_link.h"

#include <stdio.h>
#include <string.h>
#include <esp_crt_bundle.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <mqtt_client.h>

static const char *TAG = "MQTT";

static esp_mqtt_client_handle_t client;
static mqtt_unlock_cb_t unlockCb;
static bool connected;
static bool lastUnlocked;

static char devId[16];
static char topicStatus[80];
static char topicRing[80];
static char topicLockState[80];
static char topicLockSet[80];

static void publishDiscovery(void)
{
    char topic[96];
    char payload[768];

    // The device block ties both entities to one device card in Home Assistant.
    int n = snprintf(payload, sizeof(payload),
        "{\"name\":\"Doorbell\",\"unique_id\":\"%s_doorbell\",\"device_class\":\"doorbell\","
        "\"state_topic\":\"%s\",\"event_types\":[\"ring\"],"
        "\"availability_topic\":\"%s\",\"device\":{\"identifiers\":[\"%s\"],"
        "\"name\":\"Apartment buzzer\",\"manufacturer\":\"Ubald\",\"model\":\"Deluxe\"}}",
        devId, topicRing, topicStatus, devId);
    if (n <= 0 || n >= (int) sizeof(payload)) {
        ESP_LOGE(TAG, "Doorbell discovery payload too long");
        return;
    }
    snprintf(topic, sizeof(topic), "homeassistant/event/%s/doorbell/config", devId);
    esp_mqtt_client_publish(client, topic, payload, 0, 1, true);

    n = snprintf(payload, sizeof(payload),
        "{\"name\":\"Door\",\"unique_id\":\"%s_door\","
        "\"command_topic\":\"%s\",\"payload_unlock\":\"UNLOCK\",\"payload_lock\":\"LOCK\","
        "\"state_topic\":\"%s\",\"state_locked\":\"LOCKED\",\"state_unlocked\":\"UNLOCKED\","
        "\"availability_topic\":\"%s\",\"device\":{\"identifiers\":[\"%s\"]}}",
        devId, topicLockSet, topicLockState, topicStatus, devId);
    if (n <= 0 || n >= (int) sizeof(payload)) {
        ESP_LOGE(TAG, "Lock discovery payload too long");
        return;
    }
    snprintf(topic, sizeof(topic), "homeassistant/lock/%s/door/config", devId);
    esp_mqtt_client_publish(client, topic, payload, 0, 1, true);
}

static void onEvent(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    esp_mqtt_event_handle_t ev = data;
    switch ((esp_mqtt_event_id_t) id) {
    case MQTT_EVENT_CONNECTED:
        ESP_LOGI(TAG, "Connected to broker");
        connected = true;
        esp_mqtt_client_publish(client, topicStatus, "online", 0, 1, true);
        publishDiscovery();
        esp_mqtt_client_subscribe(client, topicLockSet, 1);
        esp_mqtt_client_publish(client, topicLockState, lastUnlocked ? "UNLOCKED" : "LOCKED", 0, 1, true);
        break;
    case MQTT_EVENT_DISCONNECTED:
        ESP_LOGW(TAG, "Disconnected from broker");
        connected = false;
        break;
    case MQTT_EVENT_DATA:
        // A retained UNLOCK would reopen the door on every reconnect; only live commands count.
        if (ev->retain) {
            ESP_LOGW(TAG, "Ignoring retained message");
            break;
        }
        if (ev->topic_len == (int) strlen(topicLockSet) &&
            !strncmp(ev->topic, topicLockSet, ev->topic_len) &&
            ev->data_len == 6 && !strncmp(ev->data, "UNLOCK", 6)) {
            ESP_LOGI(TAG, "Unlock requested from Home Assistant");
            if (unlockCb) {
                unlockCb();
            }
        }
        break;
    default:
        break;
    }
}

void mqttLinkStart(mqtt_unlock_cb_t onUnlock)
{
    if (CONFIG_HAB_MQTT_URI[0] == '\0') {
        ESP_LOGW(TAG, "No broker configured, Home Assistant link disabled");
        return;
    }
    unlockCb = onUnlock;

    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_STA));
    snprintf(devId, sizeof(devId), "hab_%02x%02x%02x", mac[3], mac[4], mac[5]);
    snprintf(topicStatus, sizeof(topicStatus), "heart-attack-buzzer/%s/status", devId);
    snprintf(topicRing, sizeof(topicRing), "heart-attack-buzzer/%s/doorbell", devId);
    snprintf(topicLockState, sizeof(topicLockState), "heart-attack-buzzer/%s/lock/state", devId);
    snprintf(topicLockSet, sizeof(topicLockSet), "heart-attack-buzzer/%s/lock/set", devId);

    esp_mqtt_client_config_t cfg = {
        .broker.address.uri = CONFIG_HAB_MQTT_URI,
        .credentials.username = CONFIG_HAB_MQTT_USERNAME,
        .credentials.authentication.password = CONFIG_HAB_MQTT_PASSWORD,
        .credentials.client_id = devId,
        // Broker publishes this when the board drops off without saying goodbye.
        .session.last_will = {
            .topic = topicStatus,
            .msg = "offline",
            .qos = 1,
            .retain = true,
        },
    };
    if (!strncmp(CONFIG_HAB_MQTT_URI, "mqtts://", 8)) {
        cfg.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
    }

    // A bad broker setting must not take HomeKit down with it, so failures here only log.
    client = esp_mqtt_client_init(&cfg);
    if (!client) {
        ESP_LOGE(TAG, "Cannot use broker URI, Home Assistant link disabled");
        return;
    }
    if (esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, onEvent, NULL) != ESP_OK ||
        esp_mqtt_client_start(client) != ESP_OK) {
        ESP_LOGE(TAG, "Cannot start the MQTT client, Home Assistant link disabled");
        esp_mqtt_client_destroy(client);
        client = NULL;
    }
}

void mqttLinkPublishRing(void)
{
    if (client && connected) {
        esp_mqtt_client_publish(client, topicRing, "{\"event_type\":\"ring\"}", 0, 1, false);
    }
}

void mqttLinkPublishLock(bool unlocked)
{
    lastUnlocked = unlocked;
    if (client && connected) {
        esp_mqtt_client_publish(client, topicLockState, unlocked ? "UNLOCKED" : "LOCKED", 0, 1, true);
    }
}
