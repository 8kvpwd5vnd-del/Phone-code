/*
 * app_hid.h — HID function logic for both personalities.
 * Keyboard mode: configured key + modifiers as press/release reports.
 * Gamepad mode: button 1 press/release. No key repeat.
 */

#ifndef APP_HID_H
#define APP_HID_H

#include <stdbool.h>
#include "app_config_store.h"
#include "app_button.h"

void APP_HID_Init(const APP_CONFIG *cfg);

/* Call when the device reaches CONFIGURED (registers the HID function
 * driver event handler) and on deconfigure/reset. */
void APP_HID_USBConfigured(void);
void APP_HID_USBDeconfigured(void);

/* Feed debounced button edges; sends the matching input report. */
void APP_HID_OnButtonEvent(APP_BUTTON_EVENT ev);

/* Retries a report that couldn't be queued earlier; call from main loop. */
void APP_HID_Task(void);

#endif /* APP_HID_H */
