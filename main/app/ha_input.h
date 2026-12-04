#pragma once

#include <stdbool.h>
#include "data_model.h"

/* HA's input (docs/zigbee.md#input-ha-to-device): the views and datasets the transport decodes, checked against the
 * application state by the data model's rules and applied to it. Each returns the report that answers HA, once
 * what it took is stored. HA working with the device keeps it awake. These are the device's zigbee_callbacks_t; they
 * run in the Zigbee task. */

ack_t ha_input_on_view(const view_t *view);
void  ha_input_on_dataset_entry(bool valid);
ack_t ha_input_on_dataset_commit(const dataset_commit_t *commit);
