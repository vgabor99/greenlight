#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "zigbee/zigbee.h"

/* The wake's reports to HA, and when each goes out (docs/zigbee.md#when-the-device-reports). The state machine
 * calls these at the stack's start and at three points of a wake; the values come from the application state, the
 * inputs and the battery. The order of calls is fixed and drives domain logic. All in the main task. */

/* The attributes' first values, set when the stack starts: Z2M reads them before any report (its interview, a get). */
zigbee_initial_values_t wake_reports_initial_values(uint32_t wake_number);

/* The device is on the network: after a pairing, everything at once, the wake counter last (Z2M has no cached
 * state yet). After a rejoin, only the wake counter, HA's push trigger; the rest follows from wake_reports_poll(). */
void wake_reports_joined(uint32_t wake_number, bool rejoined);

/* ACTIVE, every loop: the rest of the wake's reports once WAKE_REPORTS_DELAY_MS has passed since the rejoin, then the
 * occupancy when it changes, the battery when the console changes it, and the heartbeat. */
void wake_reports_poll(void);

/* SHUTDOWN, if joined: after a low battery the battery reports until Z2M confirms them, then the goodbye (occupancy
 * 0, awake false). True when the low-battery report was confirmed: only then may the battery latch. */
bool wake_reports_goodbye(bool low_battery);
