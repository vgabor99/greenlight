#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "app/app_state.h"

/* The UI: the application state drawn into the framebuffer (status_screen.c, docs/display.md): what
 * app/screen_content.h says should be on the screen, in Inter with Material Design Icons. */

/* Draw the state into the framebuffer and return it (FRAMEBUFFER_SIZE bytes, 1 = white). */
const uint8_t *render_frame(const app_state_t *state);

/* A frame drawn from `drawn` would look different drawn from `now`: only what the screen shows counts. */
bool render_is_outdated(const app_state_t *drawn, const app_state_t *now);
