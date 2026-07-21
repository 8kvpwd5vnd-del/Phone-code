/*
 * app_config_store.h — persisted device configuration.
 *
 * One dedicated 16 KB NVM erase page at the top of program flash, outside
 * the MSD volume. Versioned struct + CRC32; corrupt/blank loads defaults
 * (keyboard 'a', no modifiers) — never a boot failure.
 */

#ifndef APP_CONFIG_STORE_H
#define APP_CONFIG_STORE_H

#include <stdint.h>
#include <stdbool.h>

typedef enum
{
    APP_HID_MODE_KEYBOARD = 0,
    APP_HID_MODE_GAMEPAD  = 1
} APP_HID_MODE;

/* Wire/storage format — shared verbatim with MODE.CFG written by the host
 * utility (host-utility/modeswitch.py builds the same 20-byte layout). */
typedef struct __attribute__((packed))
{
    uint32_t magic;        /* 'PCM1' little-endian = 0x314D4350          */
    uint16_t version;      /* layout version, currently 1                */
    uint16_t length;       /* total struct size incl. crc                */
    uint8_t  mode;         /* APP_HID_MODE                               */
    uint8_t  keyCode;      /* HID usage (keyboard mode)                  */
    uint8_t  modifiers;    /* HID modifier bitmap (keyboard mode)        */
    uint8_t  reserved;
    uint32_t generation;   /* monotonic; firmware acts on change         */
    uint32_t crc32;        /* CRC-32 (IEEE) over all preceding bytes     */
} APP_CONFIG;

#define APP_CONFIG_MAGIC       0x314D4350u
#define APP_CONFIG_VERSION     1u

/* Top 16 KB page of 2 MB program flash; see ARCHITECTURE.md memory map. */
#define APP_CONFIG_FLASH_ADDR  0x9D1FC000u

#define APP_CONFIG_DEFAULT_KEY   0x04u  /* HID usage for 'a' */
#define APP_CONFIG_DEFAULT_MODS  0x00u

/* Loads config from flash into *cfg. Returns true if a valid stored config
 * was found; false if defaults were substituted (blank/corrupt). */
bool APP_ConfigStore_Load(APP_CONFIG *cfg);

/* Erases the config page, programs *cfg (crc recomputed), verifies by
 * read-back. Returns false on any program/verify failure. */
bool APP_ConfigStore_Save(APP_CONFIG *cfg);

/* CRC-32 (IEEE 802.3, reflected, init 0xFFFFFFFF) — also used by the
 * mode-switch scanner to validate MODE.CFG. */
uint32_t APP_Crc32(const void *data, uint32_t len);

#endif /* APP_CONFIG_STORE_H */
