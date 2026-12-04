/* greenlight: a battery-powered e-paper display that shows whether the house is closed up ("Bezárva?"), fed by
 * Home Assistant over Zigbee. See docs/README.md. app_main() sets up the parts in order, then runs the state machine. */

#include "app/app_state.h"
#include "app/battery_policy.h"
#include "app/view_freshness.h"
#include "board/battery.h"
#include "board/board.h"
#include "board/inputs.h"
#include "board/wake_reason.h"
#include "diag/console.h"
#include "diag/sample_screens.h"
#include "state_machine.h"
#include "storage/persistent_store.h"

void app_main(void)
{
    board_init_rf_switch();
    app_state_init();
    persistent_store_open();
    battery_init();
    battery_policy_init();
    console_init();
    wake_reason_init();
    view_freshness_init();
    inputs_init();
#ifdef SCREEN_DUMP
    sample_screens_dump();  /* before the state machine starts the stack, so its log does not cut into the dump */
#endif
    state_machine_run();
}
