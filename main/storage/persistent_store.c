#include <string.h>
#include "esp_log.h"
#include "nvs_flash.h"
#include "storage/persistent_store.h"

static const char *TAG = "greenlight";

static nvs_handle_t store;

/* Commit a write that NVS took (err), and log it if either step failed. True when the value is stored. */
static bool commit(esp_err_t err, const char *key)
{
    if (err == ESP_OK) {
        err = nvs_commit(store);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS: writing \"%s\" failed (%s)", key, esp_err_to_name(err));
        return false;
    }
    return true;
}

void persistent_store_open(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK(nvs_open("greenlight", NVS_READWRITE, &store));
}

uint8_t persistent_store_get_u8(const char *key)
{
    uint8_t value = 0;
    nvs_get_u8(store, key, &value);
    return value;
}

bool persistent_store_set_u8(const char *key, uint8_t value)
{
    return commit(nvs_set_u8(store, key, value), key);
}

bool persistent_store_get_u16(const char *key, uint16_t *value)
{
    return nvs_get_u16(store, key, value) == ESP_OK;
}

bool persistent_store_set_u16(const char *key, uint16_t value)
{
    return commit(nvs_set_u16(store, key, value), key);
}

bool persistent_store_get_u32(const char *key, uint32_t *value)
{
    return nvs_get_u32(store, key, value) == ESP_OK;
}

bool persistent_store_set_u32(const char *key, uint32_t value)
{
    return commit(nvs_set_u32(store, key, value), key);
}

void persistent_store_load_blob(const char *key, void *data, size_t size)
{
    size_t stored_size = size;
    if (nvs_get_blob(store, key, data, &stored_size) != ESP_OK || stored_size != size) {
        memset(data, 0, size);
    }
}

size_t persistent_store_load_blob_prefix(const char *key, void *data, size_t max_size)
{
    size_t stored_size = 0;
    memset(data, 0, max_size);
    if (nvs_get_blob(store, key, NULL, &stored_size) != ESP_OK || stored_size > max_size ||
        nvs_get_blob(store, key, data, &stored_size) != ESP_OK) {
        memset(data, 0, max_size);
        return 0;
    }
    return stored_size;
}

bool persistent_store_save_blob(const char *key, const void *data, size_t size)
{
    return commit(nvs_set_blob(store, key, data, size), key);
}

bool persistent_store_erase(const char *key)
{
    esp_err_t err = nvs_erase_key(store, key);
    return err == ESP_ERR_NVS_NOT_FOUND || commit(err, key);  /* a missing key needs no commit */
}
