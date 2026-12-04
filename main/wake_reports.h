#pragma once

#include <stdbool.h>
#include <stdint.h>

/* The wake's reports to HA, and when each goes out (docs/zigbee.md#when-the-device-reports). The state machine
 * calls these at three points of a wake; the values come from the application state, the inputs and the battery.
 * The way out from the app to Zigbee, as app/ha_input.c is the way in. All in the main task. */

/* The device is on the network: after a pairing, everything at once, the wake counter last (Z2M has no cached
 * state yet). After a rejoin, only the wake counter, HA's push trigger; the rest follows from wake_reports_poll(). */
void wake_reports_joined(uint32_t wake_number, bool rejoined);

/* ACTIVE, every loop: the answers to HA's writes that app/ha_input.c has stored (at once, also after a rejoin), the
 * rest of the wake's reports once WAKE_REPORTS_DELAY_MS has passed since the rejoin, then the occupancy when it
 * changes, the battery when the console changes it, and the heartbeat. */
void wake_reports_poll(void);

/* SHUTDOWN, if joined: the answers still due; after a low battery the battery reports until Z2M confirms them; then
 * the goodbye (occupancy 0, awake false). True when the low-battery report was confirmed: only then may the battery
 * latch. */
bool wake_reports_goodbye(bool low_battery);
