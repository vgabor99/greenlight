#pragma once

#include <stdint.h>

/* Battery measurement on D2 (docs/hardware.md#power-and-battery): VBAT through a 1:2 divider into the ADC. */

#include <stdbool.h>

/* Set the ADC up. Call once, before any other task measures (battery_init()). */
void battery_sense_init(void);

/* Measure (calibrated, averaged) and return VBAT in mV (0 if the ADC failed); with log, also log the pin voltage
 * and the VBAT it means. Safe to call from several tasks. */
uint16_t battery_sense_read_mv(bool log);
