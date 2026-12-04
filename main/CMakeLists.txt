idf_component_register(SRCS "main.c" "state_machine.c" "data_model.c"
                            "ha_link/ha_input.c" "ha_link/ha_input_ack.c" "ha_link/wake_reports.c"
                            "board/board.c" "board/inputs.c" "board/battery.c" "board/battery_sense.c" "board/usb_sense.c" "board/sleep.c" "board/wake_reason.c"
                            "storage/persistent_store.c"
                            "app/app_state.c" "app/battery_policy.c" "app/device_state.c" "app/keep_awake.c" "app/screen_content.c" "app/view_freshness.c"
                            "display/display.c"
                            "panel/epaper.c" "panel/panel.c" "panel/frame_dump.c"
                            "screen/render.c" "screen/status_screen.c"
                            "screen/bitmap_text.c" "screen/bitmaps.c" "screen/framebuffer.c"
                            "util/utf8.c"
                            "diag/console.c" "diag/sample_screens.c"
                            "zigbee/zigbee.c" "zigbee/zigbee_device.c" "zigbee/zigbee_display_input.c" "zigbee/zigbee_reports.c"
                       PRIV_REQUIRES esp_adc esp_driver_spi esp_driver_gpio esp_driver_usb_serial_jtag nvs_flash esp_timer esp_app_format
                       INCLUDE_DIRS ".")

# Build switches (CMake caches them: pass =0 to switch back):
#   idf.py -DSCREEN_DUMP=1 build    print every frame on the console for tools/fb_dump.py
#   idf.py -DSLEEP_TIMER_S=30 build a timer also ends deep sleep after 30 s (bench tests; =0 switches it off)
#   idf.py -DSIM_SLEEP=1 build      simulated sleep (wait for an input, then restart): USB and the log stay up
if(SCREEN_DUMP)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE SCREEN_DUMP=1)
endif()
if(SIM_SLEEP)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE SIM_SLEEP=1)
endif()
if(SLEEP_TIMER_S)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE SLEEP_TIMER_S=${SLEEP_TIMER_S})
endif()
