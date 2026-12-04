#include <stdbool.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "app/app_state.h"
#include "app/battery_policy.h"
#include "board/battery.h"
#include "board/inputs.h"
#include "util/elapsed_time.h"
#include "wake_reports.h"
#include "zigbee/zigbee.h"

/* ---- Timing (docs/behaviour.md#timeouts) ---- */
#define WAKE_REPORTS_DELAY_MS     2000   /* after a rejoin: the reports that follow the wake counter */
#define HEARTBEAT_MS              30000  /* ACTIVE: repeat awake + shown_view_id this often */
#define GOODBYE_TIMEOUT_MS        5000   /* SHUTDOWN: wait this long for Z2M to confirm occupancy 0 and awake false */
#define BATTERY_REPORT_TIMEOUT_MS 10000  /* SHUTDOWN: resend the low-battery report this long until Z2M confirms it */

static TickType_t joined_tick;                  /* when the device was on the network */
static TickType_t last_heartbeat_tick;
static bool       pending;                      /* after a rejoin: report_wake_state() still to do */
static bool       reported_occupancy;
static uint32_t   reported_simulation_changes;  /* battery_simulation_changes() when the battery was last reported */
static uint32_t   answered_dataset_requests;    /* app_state_dataset_hash_reports_requested() when last answered */
static uint32_t   answered_view_requests;       /* app_state_shown_view_reports_requested() when last answered */

/* The answers to HA's writes (docs/data-model.md#state-exposed-by-the-device), once app/ha_input.c has stored what
 * it took: the stored value, so after a newer write the newer one. The dataset first, the order HA writes in. */
static void report_answers(void)
{
    uint32_t dataset_requests = app_state_dataset_hash_reports_requested();
    if (dataset_requests != answered_dataset_requests) {
        answered_dataset_requests = dataset_requests;
        zigbee_report_dataset_hash(app_state_dataset_hash());
    }
    uint32_t view_requests = app_state_shown_view_reports_requested();
    if (view_requests != answered_view_requests) {
        answered_view_requests = view_requests;
        zigbee_report_shown_view_id(app_state_shown_view_id());
    }
}

/* The battery as reported: voltage, charge and whether it is low. */
static void report_battery(void)
{
    uint16_t mv = battery_voltage_mv();
    zigbee_report_battery(mv, battery_policy_charge_permille(mv), battery_policy_is_low());
}

/* The reports of a wake other than the wake counter. After a rejoin they follow the wake counter by
 * WAKE_REPORTS_DELAY_MS, so the push that the wake counter triggers is not held up by them. */
static void report_wake_state(void)
{
    zigbee_report_dataset_hash(app_state_dataset_hash());
    zigbee_report_shown_view_id(app_state_shown_view_id());
    zigbee_report_awake(true);
    report_battery();
    reported_occupancy = inputs_occupied();
    zigbee_report_occupancy(reported_occupancy);
}

void wake_reports_joined(uint32_t wake_number, bool rejoined)
{
    joined_tick = last_heartbeat_tick = xTaskGetTickCount();
    reported_occupancy = inputs_occupied();
    pending = rejoined;
    if (!rejoined) {
        report_wake_state();
    }
    zigbee_report_wake_count(wake_number);
}

/* Tell HA we are still awake. */
static void report_heartbeat(void)
{
    zigbee_report_shown_view_id(app_state_shown_view_id());
    zigbee_report_awake(true);
    zigbee_log_neighbors();
}

void wake_reports_poll(void)
{
    report_answers();  /* also within WAKE_REPORTS_DELAY_MS: HA's view usually comes then */
    if (pending) {
        if (elapsed_ms(joined_tick) < WAKE_REPORTS_DELAY_MS) {
            return;
        }
        pending = false;
        report_wake_state();
    }
    if (inputs_occupied() != reported_occupancy) {
        reported_occupancy = !reported_occupancy;
        zigbee_report_occupancy(reported_occupancy);
    }
    if (battery_simulation_changes() != reported_simulation_changes) {  /* the console */
        reported_simulation_changes = battery_simulation_changes();
        report_battery();
    }
    if (elapsed_ms(last_heartbeat_tick) >= HEARTBEAT_MS) {
        last_heartbeat_tick = xTaskGetTickCount();
        report_heartbeat();
    }
}

bool wake_reports_goodbye(bool low_battery)
{
    if (!zigbee_is_joined()) {  /* failed rejoin, unpaired, stack down: nothing to send */
        return false;
    }
    report_answers();  /* to writes stored since the last ACTIVE loop turn */
    /* HA learns why the device went quiet. */
    bool confirmed = false;
    if (low_battery) {
        uint16_t mv = battery_voltage_mv();
        confirmed = zigbee_report_battery_low(mv, battery_policy_charge_permille(mv), BATTERY_REPORT_TIMEOUT_MS);
    }
    zigbee_report_goodbye(GOODBYE_TIMEOUT_MS);
    return confirmed;
}
