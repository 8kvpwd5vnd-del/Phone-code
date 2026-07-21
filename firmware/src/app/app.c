/*
 * app.c — top-level state machine.
 *
 * Boot order matters: config is loaded and the HID personality installed
 * in APP_Initialize (before any USB attach), so the device always
 * enumerates with a coherent descriptor set. Harmony state-machine style:
 * non-blocking, no waits in event handlers.
 */

#include <xc.h>
#include "definitions.h"
#include "app.h"
#include "usb_descriptors.h"
#include "app_hid.h"
#include "app_audio.h"
#include "app_button.h"
#include "app_mode_switch.h"
#include "app_reset.h"
#include "app_debug.h"

#define SWITCH_DRAIN_MS     100u
#define CORE_TICKS_PER_MS   100000u

static APP_DATA appData;

static void usbDeviceEventHandler(USB_DEVICE_EVENT event, void *eventData,
                                  uintptr_t context)
{
    (void)context;

    switch (event)
    {
        case USB_DEVICE_EVENT_POWER_DETECTED:
            USB_DEVICE_Attach(appData.usbHandle);
            break;

        case USB_DEVICE_EVENT_POWER_REMOVED:
            USB_DEVICE_Detach(appData.usbHandle);
            appData.usbConfigured = false;
            break;

        case USB_DEVICE_EVENT_CONFIGURED:
            if (((USB_DEVICE_EVENT_DATA_CONFIGURED *)eventData)
                    ->configurationValue == 1)
            {
                APP_HID_USBConfigured();
                APP_Audio_USBConfigured();
                appData.usbConfigured = true;
                APP_DEBUG_PRINT("USB: configured\r\n");
            }
            break;

        case USB_DEVICE_EVENT_DECONFIGURED:
        case USB_DEVICE_EVENT_RESET:
            appData.usbConfigured = false;
            APP_HID_USBDeconfigured();
            APP_Audio_USBDeconfigured();
            break;

        default:
            break;
    }
}

void APP_Initialize(void)
{
    appData.state         = APP_STATE_INIT;
    appData.usbHandle     = USB_DEVICE_HANDLE_INVALID;
    appData.usbConfigured = false;

    APP_Debug_Init();

    if (APP_ConfigStore_Load(&appData.config))
    {
        APP_DEBUG_PRINT(appData.config.mode == (uint8_t)APP_HID_MODE_GAMEPAD
                        ? "CFG: gamepad\r\n" : "CFG: keyboard\r\n");
    }

    /* Personality must be installed before the host can see descriptors. */
    APP_USB_SelectPersonality((APP_HID_MODE)appData.config.mode);

    APP_Button_Init();
    APP_HID_Init(&appData.config);
    APP_Audio_Init();
    APP_ModeSwitch_Init(&appData.config);
}

void APP_Tasks(void)
{
    switch (appData.state)
    {
        case APP_STATE_INIT:
            appData.usbHandle = USB_DEVICE_Open(USB_DEVICE_INDEX_0,
                                                DRV_IO_INTENT_READWRITE);
            if (appData.usbHandle != USB_DEVICE_HANDLE_INVALID)
            {
                USB_DEVICE_EventHandlerSet(appData.usbHandle,
                                           usbDeviceEventHandler, 0);
                appData.state = APP_STATE_WAIT_FOR_POWER;
            }
            /* else: device layer not ready yet — retry next pass */
            break;

        case APP_STATE_WAIT_FOR_POWER:
            /* Attach happens in the POWER_DETECTED event. */
            appData.state = APP_STATE_RUNNING;
            break;

        case APP_STATE_RUNNING:
        {
            APP_BUTTON_EVENT ev = APP_Button_Task();
            if (ev != APP_BUTTON_EVENT_NONE)
            {
                APP_HID_OnButtonEvent(ev);
            }
            APP_HID_Task();
            APP_Audio_Task();

            if (APP_ModeSwitch_Task(appData.usbConfigured, &appData.newConfig))
            {
                if (APP_ConfigStore_Save(&appData.newConfig))
                {
                    APP_DEBUG_PRINT("MODE: saved, rebooting\r\n");
                    USB_DEVICE_Detach(appData.usbHandle);
                    appData.switchTick = _CP0_GET_COUNT();
                    appData.state = APP_STATE_SWITCHING;
                }
                else
                {
                    /* NVM failure: stay in current mode; utility will see
                     * no re-enumeration and can report the error. */
                    APP_DEBUG_PRINT("MODE: save failed, staying\r\n");
                }
            }
            break;
        }

        case APP_STATE_SWITCHING:
            if ((uint32_t)(_CP0_GET_COUNT() - appData.switchTick) >=
                (SWITCH_DRAIN_MS * CORE_TICKS_PER_MS))
            {
                APP_Reset_Now();
            }
            break;

        default:
            appData.state = APP_STATE_INIT;
            break;
    }
}
