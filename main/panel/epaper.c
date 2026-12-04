/* Driver for the Waveshare 4.2" e-paper module (400x300, SSD1683 controller).
 * Partial refresh follows Waveshare's EPD_4IN2_V2 example code. The panel's own full-refresh waveform
 * hangs (BUSY never releases), so epaper_clear() emulates it with repeated partial updates.
 * With PANEL_ROTATED_180 the controller rotates the image: RAM is written from its last address down. */

#include <string.h>
#include "board/board.h"
#include "panel/epaper.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

static const char *TAG = "epd";

/* SSD1683 commands */
#define CMD_DRIVER_OUTPUT_CONTROL    0x01
#define CMD_DEEP_SLEEP               0x10
#define CMD_DATA_ENTRY_MODE          0x11
#define CMD_SOFTWARE_RESET           0x12
#define CMD_TEMPERATURE_SENSOR       0x18
#define CMD_MASTER_ACTIVATION        0x20  /* run the display update sequence */
#define CMD_DISPLAY_UPDATE_CONTROL_1 0x21  /* RAM content options */
#define CMD_DISPLAY_UPDATE_CONTROL_2 0x22  /* the display update sequence */
#define CMD_WRITE_RAM_NEW            0x24  /* the black/white RAM: the image to show */
#define CMD_WRITE_RAM_OLD            0x26  /* the "red" RAM, which mode 2 uses as the previous image */
#define CMD_BORDER_WAVEFORM          0x3C
#define CMD_RAM_X_RANGE              0x44
#define CMD_RAM_Y_RANGE              0x45
#define CMD_RAM_X_COUNTER            0x4E
#define CMD_RAM_Y_COUNTER            0x4F

#define UPDATE_PARTIAL 0xFF  /* load temp+LUT, display mode 2 (partial waveform), ~440 ms */
#define WHITE_PASSES   1     /* passes to white in epaper_clear(); more passes make the white grainier */

/* RAM addressing. Rotated by 180 degrees, X and Y count down from the last address; X-decrement also reverses
 * the pixels within each byte (SSD1683 datasheet 8.2), so the frame bytes are sent unchanged. */
#if PANEL_ROTATED_180
#define ENTRY_MODE 0x00  /* X-, Y- */
#define X_FIRST    ((EPAPER_WIDTH - 1) / 8)
#define X_LAST     0
#define Y_FIRST    (EPAPER_HEIGHT - 1)
#define Y_LAST     0
#else
#define ENTRY_MODE 0x03  /* X+, Y+ */
#define X_FIRST    0
#define X_LAST     ((EPAPER_WIDTH - 1) / 8)
#define Y_FIRST    0
#define Y_LAST     (EPAPER_HEIGHT - 1)
#endif

#define SPI_CHUNK_BYTES 4000  /* longest SPI transfer (the bus allows 4096) */
#define FILL_BYTES      1000  /* send_fill() sends constant bytes from a buffer this long */

static spi_device_handle_t spi;

/* The first SPI or set-up error since epaper_init(). From then on no transfer is tried, and every public function
 * returns it: like a BUSY timeout, the failure is reported to panel.c, never recovered from (no abort and restart). */
static esp_err_t spi_error;

/* The panel's signal pins: epaper_power_off() drives and holds them low. */
static const int signal_pins[] = {EPAPER_PIN_SCK, EPAPER_PIN_MOSI, EPAPER_PIN_CS, EPAPER_PIN_DC, EPAPER_PIN_RST};
#define SIGNAL_PIN_COUNT (sizeof(signal_pins) / sizeof(signal_pins[0]))

/* ---- SPI ---- */

/* Keep the first error (and log it); true while there is none. */
static bool record(esp_err_t err, const char *what)
{
    if (err != ESP_OK && spi_error == ESP_OK) {
        ESP_LOGE(TAG, "%s failed (%s)", what, esp_err_to_name(err));
        spi_error = err;
    }
    return spi_error == ESP_OK;
}

static void transmit(const uint8_t *data, size_t length)
{
    if (spi_error == ESP_OK) {
        spi_transaction_t transaction = {.length = length * 8, .tx_buffer = data};
        record(spi_device_polling_transmit(spi, &transaction), "SPI transfer");
    }
}

static void send_command(uint8_t command)
{
    gpio_set_level(EPAPER_PIN_DC, 0);
    transmit(&command, 1);
}

static void send_data(const uint8_t *data, size_t length)
{
    gpio_set_level(EPAPER_PIN_DC, 1);
    while (length) {
        size_t chunk = length > SPI_CHUNK_BYTES ? SPI_CHUNK_BYTES : length;
        transmit(data, chunk);
        data += chunk;
        length -= chunk;
    }
}

/* `length` data bytes, all `byte`. */
static void send_fill(uint8_t byte, size_t length)
{
    static uint8_t fill[FILL_BYTES];  /* static: too large for the stack */
    memset(fill, byte, sizeof(fill));
    while (length) {
        size_t chunk = length > sizeof(fill) ? sizeof(fill) : length;
        send_data(fill, chunk);
        length -= chunk;
    }
}

static void send_command_with_data(uint8_t command, const uint8_t *data, size_t length)
{
    send_command(command);
    send_data(data, length);
}

/* SSD1683: BUSY is high while the controller is working. Returns an earlier SPI error at once. */
static esp_err_t wait_while_busy(void)
{
    if (spi_error != ESP_OK) {
        return spi_error;
    }
    vTaskDelay(pdMS_TO_TICKS(5));  /* give BUSY time to rise after the command */
    for (int i = 0; i < 1000; i++) {  /* ~10 s */
        if (!gpio_get_level(EPAPER_PIN_BUSY)) {
            return ESP_OK;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    ESP_LOGE(TAG, "timeout waiting for BUSY");
    return ESP_ERR_TIMEOUT;
}

/* False on the first error (recorded). */
static bool init_pins_and_spi(void)
{
    /* epaper_power_off() holds the pins low; the hold survives a reset and would block the SPI signals. */
    for (size_t i = 0; i < SIGNAL_PIN_COUNT; i++) {
        gpio_hold_dis(signal_pins[i]);
    }
    gpio_config_t outputs = {
        .pin_bit_mask = (1ULL << EPAPER_PIN_DC) | (1ULL << EPAPER_PIN_RST),
        .mode         = GPIO_MODE_OUTPUT,
    };
    gpio_config_t busy_input = {.pin_bit_mask = 1ULL << EPAPER_PIN_BUSY, .mode = GPIO_MODE_INPUT};
    if (!record(gpio_config(&outputs), "panel pin set-up") || !record(gpio_config(&busy_input), "BUSY pin set-up")) {
        return false;
    }

    spi_bus_config_t bus = {
        .mosi_io_num     = EPAPER_PIN_MOSI,
        .miso_io_num     = -1,
        .sclk_io_num     = EPAPER_PIN_SCK,
        .quadwp_io_num   = -1,
        .quadhd_io_num   = -1,
        .max_transfer_sz = 4096,
    };
    if (!record(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO), "SPI bus set-up")) {
        return false;
    }
    spi_device_interface_config_t device = {
        .clock_speed_hz = 4 * 1000 * 1000,
        .mode           = 0,
        .spics_io_num   = EPAPER_PIN_CS,
        .queue_size     = 1,
    };
    return record(spi_bus_add_device(SPI2_HOST, &device, &spi), "SPI device set-up");
}

static void hardware_reset(void)
{
    gpio_set_level(EPAPER_PIN_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(200));
    gpio_set_level(EPAPER_PIN_RST, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(EPAPER_PIN_RST, 1);
    vTaskDelay(pdMS_TO_TICKS(200));
}

/* ---- Public API ---- */

esp_err_t epaper_init(void)
{
    spi_error = ESP_OK;
    if (!init_pins_and_spi()) {
        return spi_error;
    }
    hardware_reset();
    esp_err_t err = wait_while_busy();
    if (err != ESP_OK) {
        return err;
    }

    send_command(CMD_SOFTWARE_RESET);
    if ((err = wait_while_busy()) != ESP_OK) {
        return err;
    }
    send_command_with_data(CMD_DRIVER_OUTPUT_CONTROL,                           /* 300 gate lines */
                           (uint8_t[]){(EPAPER_HEIGHT - 1) & 0xFF, (EPAPER_HEIGHT - 1) >> 8, 0x00}, 3);
    send_command_with_data(CMD_TEMPERATURE_SENSOR, (uint8_t[]){0x80}, 1);       /* the internal one */
    send_command_with_data(CMD_DISPLAY_UPDATE_CONTROL_1, (uint8_t[]){0x40, 0x00}, 2);
    send_command_with_data(CMD_BORDER_WAVEFORM, (uint8_t[]){0x05}, 1);
    send_command_with_data(CMD_DATA_ENTRY_MODE, (uint8_t[]){ENTRY_MODE}, 1);
    send_command_with_data(CMD_RAM_X_RANGE, (uint8_t[]){X_FIRST, X_LAST}, 2);
    send_command_with_data(CMD_RAM_Y_RANGE, (uint8_t[]){Y_FIRST & 0xFF, Y_FIRST >> 8, Y_LAST & 0xFF, Y_LAST >> 8}, 4);
    return wait_while_busy();
}

/* Reset the RAM address counter; it does not reliably wrap after a full write. */
static void reset_ram_cursor(void)
{
    send_command_with_data(CMD_RAM_X_COUNTER, (uint8_t[]){X_FIRST}, 1);
    send_command_with_data(CMD_RAM_Y_COUNTER, (uint8_t[]){Y_FIRST & 0xFF, Y_FIRST >> 8}, 2);
}

/* Run the update sequence that `mode` selects and wait for it. */
static esp_err_t run_update(uint8_t mode)
{
    send_command_with_data(CMD_DISPLAY_UPDATE_CONTROL_2, (uint8_t[]){mode}, 1);
    send_command(CMD_MASTER_ACTIVATION);
    return wait_while_busy();
}

/* One strong mode-2 pass to white. Mode 2 only drives pixels where new (0x24) != old (0x26), and the controller
 * scrambles its buffers after each update, so both are rewritten every pass with old = inverse of new (all white,
 * all black), which makes every pixel get driven. */
static esp_err_t drive_pass(void)
{
    reset_ram_cursor();
    send_command(CMD_WRITE_RAM_NEW);
    send_fill(0xFF, EPAPER_FRAME_BYTES);
    reset_ram_cursor();
    send_command(CMD_WRITE_RAM_OLD);
    send_fill(0x00, EPAPER_FRAME_BYTES);
    return run_update(UPDATE_PARTIAL);
}

/* Software "full refresh" to white. The panel's own full-refresh waveform (mode 1) hangs, so drive every
 * pixel to white with the working mode-2 waveform. Going to black first, or doing more passes, only made
 * the white background grainier. */
esp_err_t epaper_clear(void)
{
    send_command_with_data(CMD_DISPLAY_UPDATE_CONTROL_1, (uint8_t[]){0x40, 0x00}, 2);  /* as in init */
    send_command_with_data(CMD_BORDER_WAVEFORM, (uint8_t[]){0x05}, 1);

    for (int i = 0; i < WHITE_PASSES; i++) {
        esp_err_t err = drive_pass();
        if (err != ESP_OK) {
            return err;
        }
    }
    return ESP_OK;
}

/* Partial refresh, as in Waveshare's EPD_4IN2_V2_Display_Partial(): only the new image (0x24) is
 * written; the controller diffs it against the previous frame (0x26) and drives just the changed
 * pixels (0x22 = 0xFF). <1 s, no flash, but ghosting builds up; epaper_clear() resets it. */
esp_err_t epaper_refresh_partial(const uint8_t *frame)
{
    send_command_with_data(CMD_DISPLAY_UPDATE_CONTROL_1, (uint8_t[]){0x00, 0x00}, 2);  /* normal compare of both RAMs */
    /* Border (outside the active area): Waveshare uses 0x80 here (border floats at VCOM), which fades to
     * grey over many updates. 0x05 drives it to white on every update like the init/clear settings, but
     * touches all rows and columns each time. With 0x80 the border degraded to black, so keep 0x05. */
    send_command_with_data(CMD_BORDER_WAVEFORM, (uint8_t[]){0x05}, 1);
    reset_ram_cursor();
    send_command(CMD_WRITE_RAM_NEW);
    send_data(frame, EPAPER_FRAME_BYTES);
    return run_update(UPDATE_PARTIAL);
}

/* Both RAMs get the frame, with no update: nothing changes on the panel. The controller then takes the frame as the
 * image on the panel, and the next partial refresh drives only the pixels that differ from it. */
esp_err_t epaper_load_frame(const uint8_t *frame)
{
    reset_ram_cursor();
    send_command(CMD_WRITE_RAM_NEW);
    send_data(frame, EPAPER_FRAME_BYTES);
    reset_ram_cursor();
    send_command(CMD_WRITE_RAM_OLD);
    send_data(frame, EPAPER_FRAME_BYTES);
    return spi_error;
}

int epaper_busy_level(void)
{
    return gpio_get_level(EPAPER_PIN_BUSY);
}

/* Deep sleep (0x10 = 0x01): the controller stops driving the panel. Only a hardware reset wakes it. */
static void enter_deep_sleep(void)
{
    wait_while_busy();
    send_command_with_data(CMD_DEEP_SLEEP, (uint8_t[]){0x01}, 1);
    vTaskDelay(pdMS_TO_TICKS(100));
}

/* Release the SPI bus and drive every signal low, so nothing feeds the panel through its input pins while the
 * supply goes away. The pins stay low through ESP32 deep sleep. After an SPI error the controller may still be
 * awake; the pins go low all the same. */
void epaper_power_off(void)
{
    enter_deep_sleep();
    spi_bus_remove_device(spi);
    spi_bus_free(SPI2_HOST);
    for (size_t i = 0; i < SIGNAL_PIN_COUNT; i++) {
        gpio_reset_pin(signal_pins[i]);
        gpio_set_direction(signal_pins[i], GPIO_MODE_OUTPUT);
        gpio_set_level(signal_pins[i], 0);
        gpio_hold_en(signal_pins[i]);
    }
}
