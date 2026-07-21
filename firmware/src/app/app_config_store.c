/*
 * app_config_store.c — NVM-backed config page.
 *
 * Uses the NVM controller directly (page erase + word program) so this
 * module has no Harmony driver dependency and cannot be reached through
 * any host-writable path. PIC32MZ geometry: 16 KB erase page, 4-byte word
 * program. Reads go through KSEG1 so post-program reads bypass stale
 * cache lines.
 */

#include <string.h>
#include <xc.h>
#include <sys/kmem.h>
#include "app_config_store.h"
#include "app_debug.h"

/* NVMCON operation codes (PIC32MZ EF family reference manual, NVM section) */
#define NVMOP_WORD_PROGRAM  0x1
#define NVMOP_PAGE_ERASE    0x4

static uint32_t crcTable[256];
static bool crcTableReady = false;

uint32_t APP_Crc32(const void *data, uint32_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;

    if (!crcTableReady)
    {
        for (uint32_t i = 0; i < 256; i++)
        {
            uint32_t c = i;
            for (int k = 0; k < 8; k++)
            {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            crcTable[i] = c;
        }
        crcTableReady = true;
    }

    while (len--)
    {
        crc = crcTable[(crc ^ *p++) & 0xFFu] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

/* Performs one unlocked NVM operation. Returns false on WRERR/LVDERR. */
static bool nvmOperation(uint32_t nvmop)
{
    /* Interrupts must not split the unlock sequence. */
    uint32_t status = __builtin_disable_interrupts();

    NVMCON = _NVMCON_WREN_MASK | nvmop;
    NVMKEY = 0x0;
    NVMKEY = 0xAA996655;
    NVMKEY = 0x556699AA;
    NVMCONSET = _NVMCON_WR_MASK;

    while (NVMCON & _NVMCON_WR_MASK)
    {
        /* hardware-bounded wait: page erase < 20 ms, word < 100 us */
    }
    NVMCONCLR = _NVMCON_WREN_MASK;

    __builtin_mtc0(12, 0, status);

    return (NVMCON & (_NVMCON_WRERR_MASK | _NVMCON_LVDERR_MASK)) == 0;
}

static bool nvmErasePage(uint32_t kseg0Addr)
{
    NVMADDR = KVA_TO_PA(kseg0Addr);
    return nvmOperation(NVMOP_PAGE_ERASE);
}

static bool nvmProgramWord(uint32_t kseg0Addr, uint32_t value)
{
    NVMADDR = KVA_TO_PA(kseg0Addr);
    NVMDATA0 = value;
    return nvmOperation(NVMOP_WORD_PROGRAM);
}

static void loadDefaults(APP_CONFIG *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->magic      = APP_CONFIG_MAGIC;
    cfg->version    = APP_CONFIG_VERSION;
    cfg->length     = sizeof(APP_CONFIG);
    cfg->mode       = (uint8_t)APP_HID_MODE_KEYBOARD;
    cfg->keyCode    = APP_CONFIG_DEFAULT_KEY;
    cfg->modifiers  = APP_CONFIG_DEFAULT_MODS;
    cfg->generation = 0;
    cfg->crc32      = APP_Crc32(cfg, sizeof(*cfg) - sizeof(uint32_t));
}

bool APP_ConfigStore_Load(APP_CONFIG *cfg)
{
    const APP_CONFIG *stored =
        (const APP_CONFIG *)PA_TO_KVA1(KVA_TO_PA(APP_CONFIG_FLASH_ADDR));

    memcpy(cfg, stored, sizeof(*cfg));

    if (cfg->magic != APP_CONFIG_MAGIC)
    {
        APP_DEBUG_PRINT("CFG: defaults (blank)\r\n");
        loadDefaults(cfg);
        return false;
    }
    if (cfg->version != APP_CONFIG_VERSION || cfg->length != sizeof(APP_CONFIG) ||
        cfg->crc32 != APP_Crc32(cfg, sizeof(*cfg) - sizeof(uint32_t)) ||
        cfg->mode > (uint8_t)APP_HID_MODE_GAMEPAD)
    {
        APP_DEBUG_PRINT("CFG: defaults (corrupt)\r\n");
        loadDefaults(cfg);
        return false;
    }
    return true;
}

bool APP_ConfigStore_Save(APP_CONFIG *cfg)
{
    cfg->magic   = APP_CONFIG_MAGIC;
    cfg->version = APP_CONFIG_VERSION;
    cfg->length  = sizeof(APP_CONFIG);
    cfg->crc32   = APP_Crc32(cfg, sizeof(*cfg) - sizeof(uint32_t));

    if (!nvmErasePage(APP_CONFIG_FLASH_ADDR))
    {
        APP_DEBUG_PRINT("CFG: save ERR (erase)\r\n");
        return false;
    }

    /* Word-aligned copy: APP_CONFIG is packed, NVM programs 32-bit words. */
    uint32_t words[(sizeof(APP_CONFIG) + 3) / 4];
    memset(words, 0xFF, sizeof(words));
    memcpy(words, cfg, sizeof(APP_CONFIG));

    for (uint32_t i = 0; i < (sizeof(APP_CONFIG) + 3) / 4; i++)
    {
        if (!nvmProgramWord(APP_CONFIG_FLASH_ADDR + (i * 4u), words[i]))
        {
            APP_DEBUG_PRINT("CFG: save ERR (program)\r\n");
            return false;
        }
    }

    const APP_CONFIG *stored =
        (const APP_CONFIG *)PA_TO_KVA1(KVA_TO_PA(APP_CONFIG_FLASH_ADDR));
    if (memcmp(stored, cfg, sizeof(*cfg)) != 0)
    {
        APP_DEBUG_PRINT("CFG: save ERR (verify)\r\n");
        return false;
    }
    return true;
}
