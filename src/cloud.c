#include "cloud.h"
#include "shadow.h"
#ifdef FAN_DEVICE_CERT
#include "settings.local.h"
#else
#include "settings.example.h"
#endif
#include <string.h>
#include "esp_check.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "mqtt_client.h"
#include "nvs_flash.h"

#define TOPIC "$aws/things/" FAN_THING_NAME "/shadow/update"
#define TAG "shadow"
#define IP_READY BIT0
#define MQTT_READY BIT1

#ifdef FAN_DEVICE_CERT
extern const char client_cert[] asm("_binary_client_crt_start");
extern const char client_key[] asm("_binary_client_key_start");
#else
static const char client_cert[] = "", client_key[] = "";
#endif

typedef struct { int level; bool sync_desired; } report_t;
static EventGroupHandle_t events;
static QueueHandle_t requests, reports;

bool cloud_command(int *level)
{
    return requests && xQueueReceive(requests, level, 0) == pdTRUE;
}

void cloud_report(int level, bool sync_desired)
{
    const report_t next = {level, sync_desired};
    if (reports) xQueueOverwrite(reports, &next);
}

static void on_wifi(void *ctx, esp_event_base_t base, int32_t id, void *data)
{
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP)
        xEventGroupSetBits(events, IP_READY);
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED)
        xEventGroupClearBits(events, IP_READY | MQTT_READY);
}

static bool topic_is(esp_mqtt_event_handle_t msg, const char *expected)
{
    return msg->topic && msg->topic_len == (int)strlen(expected)
        && !memcmp(msg->topic, expected, msg->topic_len);
}

static void on_mqtt(void *ctx, esp_event_base_t base, int32_t id, void *data)
{
    esp_mqtt_event_handle_t msg = data;
    static uint32_t version;
    static const esp_mqtt_topic_t topics[] = {
        { .filter = TOPIC "/delta", .qos = 1 },
        { .filter = TOPIC "/accepted", .qos = 1 },
        { .filter = TOPIC "/rejected", .qos = 1 },
    };
    switch (id) {
    case MQTT_EVENT_CONNECTED:
        if (esp_mqtt_client_subscribe_multiple(msg->client, topics, 3) < 0)
            ESP_LOGE(TAG, "Unable to request shadow topics");
        break;
    case MQTT_EVENT_SUBSCRIBED:
        if (msg->error_handle && msg->error_handle->error_type == MQTT_ERROR_TYPE_SUBSCRIBE_FAILED) {
            ESP_LOGE(TAG, "Check the AWS IoT subscription policy");
            break;
        }
        xEventGroupSetBits(events, MQTT_READY);
        ESP_LOGI(TAG, "Subscribed to fan shadow");
        break;
    case MQTT_EVENT_DATA: {
        if (topic_is(msg, TOPIC "/rejected")) {
            ESP_LOGW(TAG, "Shadow write rejected. Check the IoT policy and document.");
            break;
        }
        if (topic_is(msg, TOPIC "/accepted")) {
            ESP_LOGI(TAG, "Shadow update accepted");
            break;
        }
        if (!topic_is(msg, TOPIC "/delta") || msg->retain || msg->current_data_offset
                || msg->data_len != msg->total_data_len) break;
        int level;
        if (shadow_delta(msg->data, msg->data_len, &version, &level)) {
            ESP_LOGI(TAG, "Requested %d%%", level);
            xQueueOverwrite(requests, &level);
        }
        break;
    }
    case MQTT_EVENT_DISCONNECTED:
        xEventGroupClearBits(events, MQTT_READY);
        ESP_LOGW(TAG, "Disconnected. Buttons remain available.");
        break;
    case MQTT_EVENT_ERROR:
        ESP_LOGW(TAG, "Check endpoint, clock, certificates and IoT policy");
        break;
    default: break;
    }
}

static esp_err_t start_wifi(void)
{
    ESP_RETURN_ON_ERROR(nvs_flash_init(), TAG, "NVS unavailable");
    ESP_RETURN_ON_ERROR(esp_netif_init(), TAG, "Network setup failed");
    ESP_RETURN_ON_ERROR(esp_event_loop_create_default(), TAG, "Event loop failed");
    if (!esp_netif_create_default_wifi_sta()) return ESP_ERR_NO_MEM;
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&init), TAG, "Wi-Fi setup failed");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED,
                        on_wifi, NULL), TAG, "Wi-Fi callback failed");
    ESP_RETURN_ON_ERROR(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                        on_wifi, NULL), TAG, "IP callback failed");
    ESP_RETURN_ON_ERROR(esp_wifi_set_storage(WIFI_STORAGE_RAM), TAG, "Wi-Fi storage failed");
    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), TAG, "Station mode failed");
    wifi_config_t config = {.sta = {.ssid = FAN_WIFI_SSID, .password = FAN_WIFI_PASSWORD}};
    ESP_RETURN_ON_ERROR(esp_wifi_set_config(WIFI_IF_STA, &config), TAG, "Check Wi-Fi settings");
    return esp_wifi_start();
}

static void network_task(void *unused)
{
    if (start_wifi() != ESP_OK) {
        ESP_LOGW(TAG, "Wi-Fi unavailable. Using buttons only.");
        vTaskDelete(NULL);
        return;
    }
    const esp_mqtt_client_config_t config = {
        .broker.address.uri = "mqtts://" FAN_IOT_ENDPOINT ":8883",
        .broker.verification.crt_bundle_attach = esp_crt_bundle_attach,
        .credentials.client_id = FAN_THING_NAME,
        .credentials.authentication.certificate = client_cert,
        .credentials.authentication.key = client_key,
        .buffer.size = 4096,
        .network.reconnect_timeout_ms = 5000,
    };
    esp_mqtt_client_handle_t client = NULL;
    bool synced = false, ready = false;
    report_t latest = {0, true};
    TickType_t sent_at = 0;
    for (;;) {
        EventBits_t bits = xEventGroupGetBits(events);
        if (!(bits & IP_READY)) {
            ready = false;
            esp_wifi_connect();
            xEventGroupWaitBits(events, IP_READY, pdFALSE, pdTRUE, pdMS_TO_TICKS(8000));
            continue;
        }
        if (!synced) {
            esp_sntp_config_t clock = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
            esp_err_t error = esp_netif_sntp_init(&clock);
            if (error != ESP_OK) {
                ESP_LOGW(TAG, "Clock unavailable. Retrying.");
                vTaskDelay(pdMS_TO_TICKS(5000));
                continue;
            }
            while (esp_netif_sntp_sync_wait(pdMS_TO_TICKS(10000)) != ESP_OK) {
                ESP_LOGW(TAG, "Waiting for time before starting TLS");
                if (!(xEventGroupGetBits(events) & IP_READY)) esp_wifi_connect();
            }
            synced = true;
        }
        if (!client) {
            client = esp_mqtt_client_init(&config);
            if (!client || esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, on_mqtt, NULL) != ESP_OK
                    || esp_mqtt_client_start(client) != ESP_OK) {
                if (client) esp_mqtt_client_destroy(client);
                client = NULL;
                ESP_LOGW(TAG, "MQTT setup failed. Retrying.");
                vTaskDelay(pdMS_TO_TICKS(5000));
                continue;
            }
        }
        if (!(bits & MQTT_READY)) {
            ready = false;
            vTaskDelay(pdMS_TO_TICKS(200));
            continue;
        }
        bool changed = xQueueReceive(reports, &latest, pdMS_TO_TICKS(100)) == pdTRUE;
        if (!ready) latest.sync_desired = true;  // The physical board wins after an outage.
        if (!ready || changed || xTaskGetTickCount() - sent_at >= pdMS_TO_TICKS(45000)) {
            char body[128];
            int len = shadow_report(body, sizeof body, latest.level, latest.sync_desired);
            if (len > 0 && esp_mqtt_client_publish(client, TOPIC, body, len, 1, 0) >= 0) {
                ESP_LOGI(TAG, "Sent powerlevel %d", latest.level);
                latest.sync_desired = false;
                sent_at = xTaskGetTickCount();
                ready = true;
            } else {
                ready = false;
                vTaskDelay(pdMS_TO_TICKS(2000));
            }
        }
    }
}

void cloud_start(void)
{
    if (!client_cert[0] || !client_key[0] || !FAN_WIFI_SSID[0] || !FAN_WIFI_PASSWORD[0]
            || !FAN_THING_NAME[0] || strpbrk(FAN_THING_NAME, "/+# ")
            || !FAN_IOT_ENDPOINT[0] || strpbrk(FAN_IOT_ENDPOINT, "/: ")) {
        ESP_LOGI(TAG, "Buttons only. Check private settings and device certificate for AWS.");
        return;
    }
    events = xEventGroupCreate();
    requests = xQueueCreate(1, sizeof(int));
    reports = xQueueCreate(1, sizeof(report_t));
    if (!events || !requests || !reports ||
            xTaskCreate(network_task, "fan_cloud", 6144, NULL, 4, NULL) != pdPASS)
        ESP_LOGE(TAG, "Cannot start the network task. Local control is available.");
}
