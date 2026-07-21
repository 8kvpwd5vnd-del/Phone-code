/*
 * app_mode_switch.h — detects the host utility's MODE.CFG on the MSD
 * volume and reports a validated, *new* configuration.
 */

#ifndef APP_MODE_SWITCH_H
#define APP_MODE_SWITCH_H

#include <stdbool.h>
#include "app_config_store.h"

void APP_ModeSwitch_Init(const APP_CONFIG *current);

/* Poll from the main loop. Returns true (once) when a valid MODE.CFG with
 * a generation differing from the running config is found; *found is then
 * the fully validated new configuration. */
bool APP_ModeSwitch_Task(bool usbConfigured, APP_CONFIG *found);

#endif /* APP_MODE_SWITCH_H */
