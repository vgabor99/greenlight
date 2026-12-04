#include <stdint.h>
#include "ha_link/ha_input_ack.h"
#include "zigbee/zigbee.h"

void ha_input_ack_shown_view(uint32_t view_id)
{
    zigbee_report_shown_view_id(view_id);
}

void ha_input_ack_dataset(uint32_t dataset_hash)
{
    zigbee_report_dataset_hash(dataset_hash);
}
