/*
 * app_debug.h — UART debug logging (PKoB4 virtual COM port).
 *
 * CROSS-CHECK: set APP_DEBUG_UART to the UART instance wired to the PKoB4
 * CDC pins on the Curiosity PIC32MZ EF 2.0 (board user guide pin table),
 * and enable that UART in MCC at 115200 8N1, polled TX. This is the only
 * place the instance is named.
 */

#ifndef APP_DEBUG_H
#define APP_DEBUG_H

#include <stdint.h>

#define APP_DEBUG_UART 6    /* UART6 assumed; verify against schematic */

void APP_Debug_Init(void);
void APP_Debug_Print(const char *s);
void APP_Debug_PrintHex32(const char *prefix, uint32_t value);

#define APP_DEBUG_PRINT(s) APP_Debug_Print(s)

#endif /* APP_DEBUG_H */
