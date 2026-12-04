#include <stdint.h>
#include "reports/answer_reports.h"
#include "zigbee/zigbee.h"

void answer_reports_shown_view(uint32_t view_id)
{
    zigbee_report_shown_view_id(view_id);
}

void answer_reports_dataset(uint32_t dataset_hash)
{
    zigbee_report_dataset_hash(dataset_hash);
}
