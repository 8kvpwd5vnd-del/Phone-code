/*
 * app_debug.c — minimal polled UART logging.
 *
 * Uses the MCC-generated UART PLIB (UARTx_Write / UARTx_TransmitterIsReady
 * naming). Blocking is acceptable here only because messages are short,
 * infrequent, and never emitted from ISR context.
 */

#include <string.h>
#include "definitions.h"
#include "app_debug.h"

void APP_Debug_Init(void)
{
    /* PLIB initialized by MCC-generated SYS_Initialize; nothing to do. */
    APP_Debug_Print("\r\n== Phone-Code boot ==\r\n");
}

void APP_Debug_Print(const char *s)
{
    /* Instance fixed by APP_DEBUG_UART in app_debug.h — change both
     * together. CROSS-CHECK: UARTx_Write signature is (void*, size_t) in
     * current csp releases; adjust if your generated PLIB differs. */
    UART6_Write((void *)s, strlen(s));
}

void APP_Debug_PrintHex32(const char *prefix, uint32_t value)
{
    static const char hex[] = "0123456789ABCDEF";
    char buf[11];

    for (int i = 0; i < 8; i++)
    {
        buf[7 - i] = hex[(value >> (i * 4)) & 0xF];
    }
    buf[8]  = '\r';
    buf[9]  = '\n';
    buf[10] = '\0';

    APP_Debug_Print(prefix);
    APP_Debug_Print(buf);
}
