#pragma once

#include <stdbool.h>
#include <stdint.h>

/* The battery rules (docs/behaviour.md#low-battery): when the battery counts as low (thresholds with hysteresis,
 * USB power overrides it), the latch kept through the sleep, the checks at boot and mid-wake, and the charge the
 * device reports. The voltage and USB power come from board/battery.h. Tasks: the state machine checks and latches;
 * the console task only logs. */

#define BATTERY_LOW_ENTER_MV 3500  /* below this the wake ends in LOW_BATTERY */
#define BATTERY_LOW_EXIT_MV  3700  /* LOW_BATTERY is left only at or above this, or on USB power */

/* Load the latch and log the battery status. After battery_init(). */
void battery_policy_init(void);

/* "battery: <mV> mV (measured|simulated), usb ..., latched <0|1>" */
void battery_policy_log_status(void);

/* Low: not on USB power and below the threshold (the exit threshold while latched). */
bool battery_policy_is_low(void);

/* BOOT, from the voltage measured at rest: true when the device must go back to LOW_BATTERY (latched and still low).
 * A latched battery that has recovered is unlatched; a battery low but not latched yet lets the boot go on, so the
 * wake reports it. */
bool battery_policy_stays_low_at_boot(void);

/* The mid-wake check, at most every BATTERY_CHECK_MS: measures again; true when the battery is low (the wake ends). */
bool battery_policy_ran_low(void);

/* The LOW_BATTERY latch: set once HA has confirmed the low-battery report. */
void battery_policy_latch(void);

/* The charge at mv in per mille, from a rough LiPo curve (docs/zigbee.md#battery). */
uint16_t battery_policy_charge_permille(uint16_t mv);
