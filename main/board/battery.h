#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Battery (docs/firmware.md#battery-and-usb-power): the measured voltage and the sensed USB power, each with a
 * console override. What counts as low is app/battery_policy.h's business. Tasks: the state machine measures, the
 * console task sets the overrides; the values are single words (volatile), read by any task. */

/* Measure the voltage; load the console's values. */
void battery_init(void);

/* Measure the voltage again (the mid-wake check); battery_voltage_mv() returns the last measurement. */
void     battery_measure(void);
uint16_t battery_voltage_mv(void);
bool     battery_on_usb_power(void);

/* "battery: <mV> mV (measured|simulated), usb <0|1> (<sensed|override>; sense <0|1>), latched <0|1>": the values,
 * where they come from, and the caller's latch. */
void battery_log_status(bool low_latched);

/* The console's battery simulation: set the values (kept through the sleep, a power cycle and a reflash, like a
 * real battery's charge; voltage 0 = the measured one), then announce them, which counts the change. */
void battery_simulate_voltage(uint16_t mv);
typedef enum {  /* stored in NVS by value (STORE_KEY_SIMULATED_USB): keep the values */
    BATTERY_USB_SENSED = 0,  /* the USB sense pin decides */
    BATTERY_USB_ON     = 1,
    BATTERY_USB_OFF    = 2,
} battery_usb_override_t;
void battery_simulate_usb_power(battery_usb_override_t usb);
void battery_announce_simulation(void);

/* Announced changes of the simulation since boot: whoever shows or reports the battery acts when this moves. */
uint32_t battery_simulation_changes(void);
