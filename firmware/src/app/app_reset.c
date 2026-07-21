/*
 * app_reset.c — PIC32MZ software reset.
 * SYSKEY unlock sequence, set RSWRST.SWRST, then a dummy read triggers
 * the reset (per the PIC32MZ EF family reference manual, Resets section).
 */

#include <xc.h>
#include "app_reset.h"

void APP_Reset_Now(void)
{
    (void)__builtin_disable_interrupts();

    SYSKEY = 0x00000000;
    SYSKEY = 0xAA996655;
    SYSKEY = 0x556699AA;

    RSWRSTSET = _RSWRST_SWRST_MASK;
    (void)RSWRST;

    while (1)
    {
        /* reset in flight */
    }
}
