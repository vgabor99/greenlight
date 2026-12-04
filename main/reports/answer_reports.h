#pragma once

#include <stdint.h>

/* The answers to HA's writes (docs/data-model.md#state-exposed-by-the-device), sent once ha_input.c has stored what
 * HA sent. I.e. acknowledgment of received data. In the Zigbee task. */

/* A view stored (new, or only its time): acknowledges it. */
void answer_reports_shown_view(uint32_t view_id);

/* A dataset stored, or already stored: acknowledges it. After an out-of-sync view: tells HA which dataset the device
 * has. */
void answer_reports_dataset(uint32_t dataset_hash);
