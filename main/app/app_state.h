#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "app/device_state.h"
#include "data_model.h"

/* The application state (docs/firmware.md#tasks-and-data-flow): the device state, the stored dataset, the view on
 * the panel and how current it is, and whether a dataset sync is under way. The state machine and the Zigbee task
 * change it; the display draws snapshots of it. A mutex guards it. The dataset and the shown view are kept in NVS
 * through the sleep.
 *
 * Tasks: the device state and the failure are written by the state machine (main task); the dataset, the shown
 * view, out-of-sync and syncing, once app_state_load() has run before the stack starts, only by app/ha_input.c in the
 * Zigbee task. That task may therefore read those
 * fields, and write them to NVS, without the lock. Every other reader takes a snapshot or a getter. The report
 * requests are counted in the Zigbee task too, and read by wake_reports.c in the main task (single words, volatile). */

/* The view on the panel with the text of each of its active lines, taken from the dataset it was for, so a new
 * dataset never changes it (docs/data-model.md#view). Stored in NVS up to its last line (app_state.c): keep the layout. */
typedef struct {
    view_t  view;        /* view.id 0 = nothing shown */
    uint8_t line_count;  /* active lines; 0 = All OK */
    char    lines[DATASET_MAX_LINES][LINE_MAX_BYTES + 1];  /* in dataset order, "II|name|state" */
} shown_view_t;

/* Everything the screen may show, at one moment (app_state_snapshot()). */
typedef struct {
    device_state_t state;
    failure_t      failure;
    shown_view_t   shown;        /* the view on the panel */
    bool           syncing;      /* dataset entries arrived and their commit has not */
    bool           out_of_sync;  /* the last view received was for another dataset */
    bool           stale;        /* the shown view is out of date (docs/data-model.md#staleness-flag) */
    int64_t        age_ms;       /* age of the last received view, -1 = unknown (logged) */
} app_state_t;

void app_state_init(void);  /* before any other call */
void app_state_load(void);  /* the stored dataset and view */
void app_state_erase_stored(void);

void app_state_set_device_state(device_state_t state);

/* This wake failed: from now on the screen shows it whatever the state. FAILURE_NONE while the wake goes well. */
void           app_state_set_failure(failure_t failure);
failure_t      app_state_failure(void);

uint32_t app_state_dataset_hash(void);   /* 0 = no dataset */
uint32_t app_state_shown_view_id(void);  /* 0 = nothing shown */
bool     app_state_view_received(void);  /* a view was applied in this wake */

/* HA's input asks to be told back (docs/data-model.md#state-exposed-by-the-device): app/ha_input.c counts a request
 * once what it took is stored; wake_reports.c reports the stored value when a count moves. */
void     app_state_request_shown_view_report(void);    /* a view stored (new or time only) */
void     app_state_request_dataset_hash_report(void);  /* a commit stored or already stored; an out-of-sync view */
uint32_t app_state_shown_view_reports_requested(void);
uint32_t app_state_dataset_hash_reports_requested(void);

void app_state_snapshot(app_state_t *state);

/* HA's input, once app/ha_input.c has checked it. A view: NEW shows it, TIME_ONLY renews it; false when the shown
 * view could not be written to NVS. A dataset: false when it could not be written to NVS, and then nothing changes. */
bool app_state_apply_view(const view_t *view, view_result_t result);
bool app_state_store_dataset(const dataset_t *dataset);
void app_state_set_syncing(bool syncing);  /* a valid dataset entry starts a sync, a ds_commit ends it */
