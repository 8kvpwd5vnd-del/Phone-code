/*
 * app_button.c — 20 ms debounce using the free-running core timer.
 *
 * SW1 on the Curiosity 2.0 is active-low with pull-up (MCC pin name
 * BTN_MODE → generated BTN_MODE_Get()). State machine samples on every
 * task call but commits an edge only after the level has been stable for
 * the debounce window.
 */

#include <xc.h>
#include "definitions.h"
#include "app_button.h"

#define DEBOUNCE_MS        20u
/* Core timer runs at CPU/2 = 100 MHz on the 200 MHz Curiosity config. */
#define CORE_TICKS_PER_MS  100000u

static bool     stableLevel;     /* debounced level, true = pressed */
static bool     lastRawLevel;
static uint32_t lastChangeTick;

static inline bool rawPressed(void)
{
    return (BTN_MODE_Get() == 0);   /* active low */
}

void APP_Button_Init(void)
{
    stableLevel    = rawPressed();
    lastRawLevel   = stableLevel;
    lastChangeTick = _CP0_GET_COUNT();
}

APP_BUTTON_EVENT APP_Button_Task(void)
{
    bool     raw = rawPressed();
    uint32_t now = _CP0_GET_COUNT();

    if (raw != lastRawLevel)
    {
        lastRawLevel   = raw;
        lastChangeTick = now;
        return APP_BUTTON_EVENT_NONE;
    }

    if (raw != stableLevel &&
        (uint32_t)(now - lastChangeTick) >= (DEBOUNCE_MS * CORE_TICKS_PER_MS))
    {
        stableLevel = raw;
        return raw ? APP_BUTTON_EVENT_PRESSED : APP_BUTTON_EVENT_RELEASED;
    }

    return APP_BUTTON_EVENT_NONE;
}
