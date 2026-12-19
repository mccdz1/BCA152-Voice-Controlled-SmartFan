#include "fan.h"
#include "cloud.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const gpio_num_t buttons[] = { FAN_BTN_STOP, FAN_BTN_LOW, FAN_BTN_NORMAL, FAN_BTN_HIGH };
static const gpio_num_t relays[] = { FAN_RELAY_LOW, FAN_RELAY_NORMAL, FAN_RELAY_HIGH };

static void setup_pins(void)
{
    ESP_ERROR_CHECK(gpio_set_level(FAN_OE, 0));
    ESP_ERROR_CHECK(gpio_set_direction(FAN_OE, GPIO_MODE_OUTPUT));
    for (int i = 0; i < 3; ++i) {
        ESP_ERROR_CHECK(gpio_set_level(relays[i], 1));
        ESP_ERROR_CHECK(gpio_set_direction(relays[i], GPIO_MODE_OUTPUT));
    }
    for (int i = 0; i < 4; ++i) {
        ESP_ERROR_CHECK(gpio_set_direction(buttons[i], GPIO_MODE_INPUT));
        ESP_ERROR_CHECK(gpio_set_pull_mode(buttons[i], GPIO_PULLUP_ONLY));
    }
    ESP_ERROR_CHECK(gpio_set_level(FAN_OE, 1));
}

static void set_relays(int level)
{
    const unsigned selected = fan_relay_mask(level);
    for (int i = 0; i < 3; ++i)
        ESP_ERROR_CHECK(gpio_set_level(relays[i], !(selected & (1u << i))));
    ESP_LOGI("fan", "Relay selection %d%%", level);
}

void app_main(void)
{
    setup_pins();
    fan_buttons_t keys = {0};
    fan_drive_t drive = {0};
    int active = 0;
    bool pending = false, sync_desired = false;
    cloud_start();
    ESP_LOGI("fan", "Ready. All relays off.");
    while (true) {
        const uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
        unsigned mask = 0;
        for (int i = 0; i < 4; ++i)
            if (!gpio_get_level(buttons[i])) mask |= 1u << i;

        const int pressed = fan_button(&keys, mask, now);
        int requested = 0;
        const bool remote = cloud_command(&requested);
        if (remote || (pressed >= 0 && pressed != drive.target)) {
            fan_request(&drive, pressed >= 0 ? pressed : requested, now);
            // Also settle a raw console request such as 50 to a reachable speed.
            sync_desired = pressed >= 0 || drive.target != requested;
            pending = true;
        }

        const int output = fan_output(&drive, now);
        if (active != output) {
            set_relays(output);
            active = output;
        }
        if (pending && !drive.waiting) {
            cloud_report(active, sync_desired);
            pending = false;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
