/*
 * app.h — top-level application (replaces the MCC-generated app.h;
 * APP_Initialize/APP_Tasks are called from generated main/SYS code).
 */

#ifndef APP_H
#define APP_H

#include <stdbool.h>
#include "usb/usb_device.h"
#include "app_config_store.h"

typedef enum
{
    APP_STATE_INIT = 0,          /* open device layer (retries)          */
    APP_STATE_WAIT_FOR_POWER,    /* attach on VBUS detect                */
    APP_STATE_RUNNING,           /* normal operation                     */
    APP_STATE_SWITCHING          /* config saved; detach, drain, reset   */
} APP_STATE;

typedef struct
{
    APP_STATE         state;
    USB_DEVICE_HANDLE usbHandle;
    bool              usbConfigured;
    APP_CONFIG        config;        /* active (booted) configuration    */
    APP_CONFIG        newConfig;     /* pending configuration (switch)   */
    uint32_t          switchTick;    /* detach timestamp (core timer)    */
} APP_DATA;

void APP_Initialize(void);
void APP_Tasks(void);

#endif /* APP_H */
