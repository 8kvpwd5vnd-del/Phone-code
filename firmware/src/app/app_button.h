/*
 * app_button.h — debounced user button (SW1, MCC pin name BTN_MODE).
 * Edge events only; no repeat.
 */

#ifndef APP_BUTTON_H
#define APP_BUTTON_H

#include <stdbool.h>

typedef enum
{
    APP_BUTTON_EVENT_NONE = 0,
    APP_BUTTON_EVENT_PRESSED,
    APP_BUTTON_EVENT_RELEASED
} APP_BUTTON_EVENT;

void APP_Button_Init(void);

/* Call from the main task loop; returns at most one edge per call. */
APP_BUTTON_EVENT APP_Button_Task(void);

#endif /* APP_BUTTON_H */
