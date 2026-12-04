#include <stdbool.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "app/battery_policy.h"
#include "board/battery.h"
#include "storage/persistent_store.h"
#include "util/elapsed_time.h"

static const char *TAG = "greenlight";

#define BATTERY_CHECK_MS 1000  /* mid-wake battery check period (docs/behaviour.md#timeouts) */

static volatile bool latched;  /* the latch makes the exit threshold apply (hysteresis) */

void battery_policy_init(void)
{
    latched = persistent_store_get_u8(STORE_KEY_LOW_BATTERY);
    battery_policy_log_status();
}

void battery_policy_log_status(void)
{
    battery_log_status(latched);
}

bool battery_policy_is_low(void)
{
    return !battery_on_usb_power() && battery_voltage_mv() < (latched ? BATTERY_LOW_EXIT_MV : BATTERY_LOW_ENTER_MV);
}

static void set_latched(bool value)
{
    latched = value;
    persistent_store_set_u8(STORE_KEY_LOW_BATTERY, value);
}

bool battery_policy_stays_low_at_boot(void)
{
    if (latched) {
        if (battery_policy_is_low()) {
            ESP_LOGW(TAG, "boot: battery still low (%u mV)", battery_voltage_mv());
            return true;  /* the panel still shows the battery screen */
        }
        ESP_LOGI(TAG, "boot: battery recovered (%u mV%s)", battery_voltage_mv(), battery_on_usb_power() ? ", USB" : "");
        set_latched(false);
    } else if (battery_policy_is_low()) {
        /* Not latched yet: boot on, so the first mid-wake check ends the wake with the battery_low report */
        ESP_LOGW(TAG, "boot: battery low (%u mV): reporting it, then shutting down", battery_voltage_mv());
    }
    return false;
}

bool battery_policy_ran_low(void)
{
    static TickType_t last_check;
    if (elapsed_ms(last_check) < BATTERY_CHECK_MS) {
        return false;
    }
    last_check = xTaskGetTickCount();
    battery_measure();
    if (!battery_policy_is_low()) {
        return false;
    }
    ESP_LOGW(TAG, "battery low (%u mV): shutting down", battery_voltage_mv());
    return true;
}

void battery_policy_latch(void)
{
    set_latched(true);
}

/* Interpolated in a rough open-circuit voltage curve. 100 % is what this device reads on a full cell. */
uint16_t battery_policy_charge_permille(uint16_t mv)
{
    static const struct {
        uint16_t mv;
        uint16_t permille;
    } curve[] = {
        {3300, 0}, {3500, 50}, {3600, 120}, {3700, 300}, {3800, 500}, {4000, 800}, {4100, 1000},
    };
    const int points = sizeof(curve) / sizeof(curve[0]);
    if (mv <= curve[0].mv) {
        return 0;
    }
    for (int i = 1; i < points; i++) {
        if (mv < curve[i].mv) {
            return curve[i - 1].permille + (uint32_t)(curve[i].permille - curve[i - 1].permille) *
                                               (mv - curve[i - 1].mv) / (curve[i].mv - curve[i - 1].mv);
        }
    }
    return 1000;
}
