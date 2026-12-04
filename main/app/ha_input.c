#include "esp_log.h"
#include "app/app_state.h"
#include "app/ha_input.h"
#include "app/keep_awake.h"

static const char *TAG = "greenlight";

/* How long HA's writes keep the device awake (docs/behaviour.md#timeouts) */
#define DATASET_SYNC_HOLD_MS 20000  /* after a ds_entry or ds_commit: the next part, or the view after it */
#define RESYNC_HOLD_MS       20000  /* after an out-of-sync view: HA sees dataset_hash and starts the sync */

static const ack_t NO_ANSWER = {.attribute = ACK_NONE};

ack_t ha_input_on_view(const view_t *view)
{
    view_result_t result = data_model_check_view(view, app_state_dataset_hash(), app_state_shown_view_id());
    switch (result) {
    case VIEW_INCOMPLETE:
        ESP_LOGW(TAG, "view %06lx incomplete: id 0", (unsigned long)view->id);
        return NO_ANSWER;
    case VIEW_OUT_OF_SYNC:
        ESP_LOGW(TAG, "view %06lx out of sync: for dataset %06lx, stored %06lx", (unsigned long)view->id,
                 (unsigned long)view->dataset_hash, (unsigned long)app_state_dataset_hash());
        app_state_apply_view(view, result);  /* stores nothing */
        keep_awake_for(RESYNC_HOLD_MS);  /* stay awake for the resync */
        return (ack_t){ACK_DATASET_HASH, app_state_dataset_hash()};  /* tells HA which dataset the device has */
    case VIEW_NEW:
    case VIEW_TIME_ONLY:
        ESP_LOGI(TAG, "view %06lx %s: bits %08lx time %lu", (unsigned long)view->id,
                 result == VIEW_NEW ? "accepted" : "time only", (unsigned long)view->bits,
                 (unsigned long)view->time);
        if (!app_state_apply_view(view, result)) {  /* stored before it is acknowledged */
            ESP_LOGW(TAG, "view %06lx not stored: not acknowledged", (unsigned long)view->id);
            return NO_ANSWER;
        }
        return (ack_t){ACK_SHOWN_VIEW_ID, view->id};
    }
    return NO_ANSWER;
}

void ha_input_on_dataset_entry(bool valid)
{
    if (valid) {
        app_state_set_syncing(true);
    }
    keep_awake_for(DATASET_SYNC_HOLD_MS);
}

ack_t ha_input_on_dataset_commit(const dataset_commit_t *commit)
{
    ack_t ack = NO_ANSWER;
    if (!commit->well_formed) {
        ESP_LOGW(TAG, "ds_commit %06lx: bad count %u", (unsigned long)commit->hash, commit->count);
    } else if (commit->hash == app_state_dataset_hash()) {
        ESP_LOGI(TAG, "ds_commit %06lx: already stored", (unsigned long)commit->hash);
        ack = (ack_t){ACK_DATASET_HASH, commit->hash};  /* acknowledged again */
    } else if (!commit->dataset) {
        ESP_LOGW(TAG, "ds_commit %06lx rejected: entry %02d missing a part or for another dataset",
                 (unsigned long)commit->hash, commit->first_missing);
    } else if (app_state_store_dataset(commit->dataset)) {  /* stored before it is acknowledged */
        ESP_LOGI(TAG, "ds_commit %06lx accepted: %u entries", (unsigned long)commit->hash, commit->count);
        ack = (ack_t){ACK_DATASET_HASH, commit->hash};
    } else {
        ESP_LOGW(TAG, "ds_commit %06lx not stored: not acknowledged", (unsigned long)commit->hash);
    }
    app_state_set_syncing(false);
    keep_awake_for(DATASET_SYNC_HOLD_MS);
    return ack;
}
