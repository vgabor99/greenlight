#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "app/app_state.h"
#include "app/view_freshness.h"
#include "persistent_store.h"

static const char *TAG = "greenlight";

/* The dataset is stored in NVS as is (STORE_KEY_DATASET): its layout must not change. */
_Static_assert(sizeof(dataset_t) == 2088, "the stored dataset's layout");
/* The shown view is stored as far as its lines go (STORE_KEY_SHOWN_VIEW): the header and line_count lines, so a
 * write costs flash in proportion to what is shown (a time-only view rewrites it every few seconds while awake). */
#define SHOWN_VIEW_HEADER_BYTES offsetof(shown_view_t, lines)
_Static_assert(SHOWN_VIEW_HEADER_BYTES == 17 && sizeof(((shown_view_t *)0)->lines[0]) == 65, "the stored view's layout");

static size_t shown_view_stored_size(const shown_view_t *view)
{
    return SHOWN_VIEW_HEADER_BYTES + view->line_count * sizeof(view->lines[0]);
}

static SemaphoreHandle_t  lock;
static device_state_t     device_state;
static volatile failure_t current_failure;
static dataset_t          dataset;
static shown_view_t       shown;
static bool               out_of_sync;    /* the last view received was for another dataset (not stored) */
static bool               syncing;        /* dataset entries arrived and their commit has not */
static volatile bool      view_received;  /* a view was applied in this wake (VIEW_WAIT_MS) */
static volatile uint32_t  shown_view_reports_requested;
static volatile uint32_t  dataset_hash_reports_requested;

void app_state_init(void)
{
    lock = xSemaphoreCreateMutex();
}

void app_state_load(void)
{
    persistent_store_load_blob(STORE_KEY_DATASET, &dataset, sizeof(dataset));
    /* A blob whose size does not fit its line count (another layout, such as the old laid-out rows) is no view. */
    size_t stored_size = persistent_store_load_blob_prefix(STORE_KEY_SHOWN_VIEW, &shown, sizeof(shown));
    if (stored_size != shown_view_stored_size(&shown) || shown.line_count > DATASET_MAX_LINES) {
        memset(&shown, 0, sizeof(shown));
    }
}

/* Nothing is known about the panel any more. */
void app_state_erase_stored(void)
{
    persistent_store_erase(STORE_KEY_DATASET);
    persistent_store_erase(STORE_KEY_SHOWN_VIEW);
}

void app_state_set_device_state(device_state_t state)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    device_state = state;
    xSemaphoreGive(lock);
}

void app_state_set_failure(failure_t failure)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    current_failure = failure;
    xSemaphoreGive(lock);
}

failure_t app_state_failure(void)
{
    return current_failure;
}

uint32_t app_state_dataset_hash(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    uint32_t hash = dataset.hash;
    xSemaphoreGive(lock);
    return hash;
}

uint32_t app_state_shown_view_id(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    uint32_t id = shown.view.id;
    xSemaphoreGive(lock);
    return id;
}

bool app_state_view_received(void)
{
    return view_received;
}

void app_state_request_shown_view_report(void)
{
    shown_view_reports_requested++;
}

void app_state_request_dataset_hash_report(void)
{
    dataset_hash_reports_requested++;
}

uint32_t app_state_shown_view_reports_requested(void)
{
    return shown_view_reports_requested;
}

uint32_t app_state_dataset_hash_reports_requested(void)
{
    return dataset_hash_reports_requested;
}

void app_state_snapshot(app_state_t *state)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    state->state       = device_state;
    state->failure     = current_failure;
    state->shown       = shown;
    state->syncing     = syncing;
    state->out_of_sync = out_of_sync;
    xSemaphoreGive(lock);
    state->stale  = view_freshness_is_stale();
    state->age_ms = view_freshness_age_ms();
}

/* Show the view: take the text of its active lines from the dataset. */
static void show_view(const view_t *view)
{
    memset(&shown, 0, sizeof(shown));
    shown.view = *view;
    for (int line = 0; line < dataset.count; line++) {
        if (data_model_line_active(view, line)) {
            memcpy(shown.lines[shown.line_count++], dataset.text[line], sizeof(shown.lines[0]));
        }
    }
}

static void log_shown_view(void)
{
    ESP_LOGI(TAG, "view %06lx: %u active lines%s", (unsigned long)shown.view.id, shown.line_count,
             shown.line_count ? "" : " (All OK)");
    for (int i = 0; i < shown.line_count; i++) {
        ESP_LOGI(TAG, "  %d: %s", i + 1, shown.lines[i]);
    }
}

bool app_state_apply_view(const view_t *view, view_result_t result)
{
    bool accepted = result == VIEW_NEW || result == VIEW_TIME_ONLY;
    xSemaphoreTake(lock, portMAX_DELAY);
    out_of_sync = result == VIEW_OUT_OF_SYNC;
    if (accepted) {
        view_received = true;
        view_freshness_renew();
    }
    if (result == VIEW_NEW) {
        show_view(view);
    } else if (result == VIEW_TIME_ONLY) {
        shown.view.time = view->time;
    }
    xSemaphoreGive(lock);
    /* Shown even if the write fails: HA, not acknowledged, sends the view again, and that rewrites it. */
    bool stored = !accepted || persistent_store_save_blob(STORE_KEY_SHOWN_VIEW, &shown, shown_view_stored_size(&shown));
    if (result == VIEW_NEW) {
        log_shown_view();
    }
    return stored;
}

bool app_state_store_dataset(const dataset_t *new_dataset)
{
    /* NVS first: a dataset only in RAM would count as "already stored" when HA sends its commit again. */
    if (!persistent_store_save_blob(STORE_KEY_DATASET, new_dataset, sizeof(*new_dataset))) {
        return false;
    }
    xSemaphoreTake(lock, portMAX_DELAY);
    dataset = *new_dataset;
    xSemaphoreGive(lock);
    ESP_LOGI(TAG, "dataset %06lx stored: %u lines", (unsigned long)new_dataset->hash, new_dataset->count);
    return true;
}

void app_state_set_syncing(bool sync)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    syncing = sync;
    xSemaphoreGive(lock);
}
