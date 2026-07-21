/*
 * app_mode_switch.c — filesystem-agnostic MODE.CFG detection.
 *
 * The utility writes a 20-byte record (same layout as APP_CONFIG) into
 * MODE.CFG at the volume root. Rather than parsing FAT structures, the
 * whole 256 KB region is scanned at sector granularity for the magic —
 * files this small are stored contiguously at a sector boundary by every
 * FAT implementation. Scan cost: 512 sectors × 4-byte compare every
 * 250 ms, negligible.
 *
 * The generation counter (not file presence) gates the switch, so the
 * file may legitimately remain on the volume forever.
 *
 * Reads go through KSEG1 to see fresh NVM contents after MSD writes.
 */

#include <string.h>
#include <xc.h>
#include <sys/kmem.h>
#include "app_mode_switch.h"
#include "app_msd.h"
#include "app_debug.h"

#define SCAN_PERIOD_MS      250u
#define CORE_TICKS_PER_MS   100000u

static uint32_t currentGeneration;
static uint32_t lastScanTick;

static bool validateRecord(const APP_CONFIG *rec, APP_CONFIG *out)
{
    APP_CONFIG local;

    memcpy(&local, rec, sizeof(local));

    if (local.magic != APP_CONFIG_MAGIC ||
        local.version != APP_CONFIG_VERSION ||
        local.length != sizeof(APP_CONFIG) ||
        local.mode > (uint8_t)APP_HID_MODE_GAMEPAD)
    {
        return false;
    }
    if (local.crc32 != APP_Crc32(&local, sizeof(local) - sizeof(uint32_t)))
    {
        return false;
    }
    /* Keyboard mode must carry a sane, non-reserved usage code. */
    if (local.mode == (uint8_t)APP_HID_MODE_KEYBOARD &&
        (local.keyCode < 0x04u || local.keyCode > 0x65u))
    {
        return false;
    }

    *out = local;
    return true;
}

void APP_ModeSwitch_Init(const APP_CONFIG *current)
{
    currentGeneration = current->generation;
    lastScanTick      = _CP0_GET_COUNT();
}

bool APP_ModeSwitch_Task(bool usbConfigured, APP_CONFIG *found)
{
    uint32_t now = _CP0_GET_COUNT();

    if (!usbConfigured)
    {
        lastScanTick = now;
        return false;
    }
    if ((uint32_t)(now - lastScanTick) < (SCAN_PERIOD_MS * CORE_TICKS_PER_MS))
    {
        return false;
    }
    lastScanTick = now;

    const uint8_t *volume =
        (const uint8_t *)PA_TO_KVA1(KVA_TO_PA((uint32_t)gAppMsdImage));

    for (uint32_t sector = 0; sector < APP_MSD_SECTOR_COUNT; sector++)
    {
        const APP_CONFIG *rec =
            (const APP_CONFIG *)(volume + (sector * APP_MSD_SECTOR_SIZE));

        if (rec->magic != APP_CONFIG_MAGIC)
        {
            continue;
        }
        if (!validateRecord(rec, found))
        {
            continue;
        }
        if (found->generation == currentGeneration)
        {
            continue;   /* already applied */
        }

        APP_Debug_PrintHex32("MODE: found gen ", found->generation);
        currentGeneration = found->generation;
        return true;
    }
    return false;
}
