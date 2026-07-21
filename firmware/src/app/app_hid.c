/*
 * app_hid.c — button edges → HID input reports.
 *
 * Report formats:
 *   keyboard: 8 bytes [modifiers, 0, key1, 0, 0, 0, 0, 0]
 *   gamepad:  1 byte  [bit0 = button 1]
 *
 * One report in flight at a time (send queue size 1); if the pipe is busy
 * the latest desired state is kept pending and pushed from APP_HID_Task /
 * the REPORT_SENT event, so a fast press+release never deadlocks.
 */

#include <string.h>
#include "definitions.h"
#include "usb/usb_device_hid.h"
#include "app_hid.h"
#include "app_debug.h"

static const APP_CONFIG *config;
static bool configured;
static volatile bool reportBusy;
static bool pendingValid;
static bool pendingPressed;

static USB_DEVICE_HID_TRANSFER_HANDLE txHandle;

/* USB_ALIGN: coherent/aligned as required by the device stack for DMA. */
static uint8_t USB_ALIGN kbdReport[8];
static uint8_t USB_ALIGN padReport[1];
static uint8_t USB_ALIGN ledReport[1];

static void sendState(bool pressed)
{
    USB_DEVICE_HID_RESULT res;

    if (!configured)
    {
        return;
    }
    if (reportBusy)
    {
        pendingValid   = true;
        pendingPressed = pressed;
        return;
    }

    if (config->mode == (uint8_t)APP_HID_MODE_GAMEPAD)
    {
        padReport[0] = pressed ? 0x01 : 0x00;
        reportBusy = true;
        res = USB_DEVICE_HID_ReportSend(USB_DEVICE_HID_INDEX_0, &txHandle,
                                        padReport, sizeof(padReport));
    }
    else
    {
        memset(kbdReport, 0, sizeof(kbdReport));
        if (pressed)
        {
            kbdReport[0] = config->modifiers;
            kbdReport[2] = config->keyCode;
        }
        reportBusy = true;
        res = USB_DEVICE_HID_ReportSend(USB_DEVICE_HID_INDEX_0, &txHandle,
                                        kbdReport, sizeof(kbdReport));
    }

    if (res != USB_DEVICE_HID_RESULT_OK)
    {
        reportBusy     = false;
        pendingValid   = true;
        pendingPressed = pressed;
    }
}

/* CROSS-CHECK: event set matches Harmony 3 usb hid_keyboard demo; align
 * enum names with your usb package if they differ. */
static USB_DEVICE_HID_EVENT_RESPONSE hidEventHandler(
    USB_DEVICE_HID_INDEX index, USB_DEVICE_HID_EVENT event,
    void *eventData, uintptr_t context)
{
    (void)index; (void)context;

    switch (event)
    {
        case USB_DEVICE_HID_EVENT_REPORT_SENT:
            reportBusy = false;
            break;

        case USB_DEVICE_HID_EVENT_SET_REPORT:
            /* Keyboard LED state; received then ignored. */
            USB_DEVICE_ControlReceive(USB_DEVICE_INDEX_0 /* CROSS-CHECK:
                demos pass the device layer handle here via context */,
                ledReport, sizeof(ledReport));
            break;

        case USB_DEVICE_HID_EVENT_CONTROL_TRANSFER_DATA_RECEIVED:
            USB_DEVICE_ControlStatus(USB_DEVICE_INDEX_0,
                                     USB_DEVICE_CONTROL_STATUS_OK);
            break;

        case USB_DEVICE_HID_EVENT_SET_IDLE:
        case USB_DEVICE_HID_EVENT_SET_PROTOCOL:
            USB_DEVICE_ControlStatus(USB_DEVICE_INDEX_0,
                                     USB_DEVICE_CONTROL_STATUS_OK);
            break;

        default:
            break;
    }
    return USB_DEVICE_HID_EVENT_RESPONSE_NONE;
}

void APP_HID_Init(const APP_CONFIG *cfg)
{
    config       = cfg;
    configured   = false;
    reportBusy   = false;
    pendingValid = false;
}

void APP_HID_USBConfigured(void)
{
    USB_DEVICE_HID_EventHandlerSet(USB_DEVICE_HID_INDEX_0,
                                   hidEventHandler, 0);
    configured   = true;
    reportBusy   = false;
    pendingValid = false;
}

void APP_HID_USBDeconfigured(void)
{
    configured   = false;
    reportBusy   = false;
    pendingValid = false;
}

void APP_HID_OnButtonEvent(APP_BUTTON_EVENT ev)
{
    if (ev == APP_BUTTON_EVENT_PRESSED)
    {
        sendState(true);
    }
    else if (ev == APP_BUTTON_EVENT_RELEASED)
    {
        sendState(false);
    }
}

void APP_HID_Task(void)
{
    if (pendingValid && !reportBusy && configured)
    {
        pendingValid = false;
        sendState(pendingPressed);
    }
}
