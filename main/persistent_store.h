#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* State that survives the deep sleep (a wake is a reset): NVS, namespace "greenlight". The Zigbee stack keeps the
 * network in the same partition. The key strings address state stored on devices: never change them. */
#define STORE_KEY_PAIR_ON_BOOT      "pair_now"  /* u8: start pairing right after the next boot (ERASE_NETWORK) */
#define STORE_KEY_WAKE_COUNT        "wake_n"    /* u32: the wake counter (docs/zigbee.md#state-device-to-ha) */
#define STORE_KEY_DATASET           "ds"        /* blob: the dataset (docs/data-model.md#dataset) */
#define STORE_KEY_SHOWN_VIEW        "view"      /* blob: the view on the panel with its active lines; its id is shown_view_id */
#define STORE_KEY_SIMULATED_MV      "sim_mv"    /* u16: the battery voltage override, 0 = measured (docs/firmware.md#battery-and-usb-power) */
#define STORE_KEY_SIMULATED_USB     "sim_usb"   /* u8: the USB power override: 0 sensed, 1 USB, 2 battery */
#define STORE_KEY_LOW_BATTERY       "bat_low"   /* u8: the LOW_BATTERY latch */

/* Writes return false when NVS refuses them, and log it; the caller decides what that means. */

/* Open the namespace; an NVS partition that is full or from a newer format is erased first. Aborts if NVS cannot
 * be used at all. */
void persistent_store_open(void);

uint8_t persistent_store_get_u8(const char *key);  /* 0 when missing */
bool    persistent_store_set_u8(const char *key, uint8_t value);
bool    persistent_store_get_u16(const char *key, uint16_t *value);  /* false when missing */
bool    persistent_store_set_u16(const char *key, uint16_t value);
bool    persistent_store_get_u32(const char *key, uint32_t *value);  /* false when missing */
bool    persistent_store_set_u32(const char *key, uint32_t value);

/* Fills data with zeros when the blob is missing or has another size. */
void persistent_store_load_blob(const char *key, void *data, size_t size);
/* A blob of up to max_size bytes, the rest of data filled with zeros. Returns its size, 0 when missing or larger. */
size_t persistent_store_load_blob_prefix(const char *key, void *data, size_t max_size);
bool persistent_store_save_blob(const char *key, const void *data, size_t size);
bool persistent_store_erase(const char *key);
