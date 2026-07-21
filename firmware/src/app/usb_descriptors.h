/*
 * usb_descriptors.h — single table-driven descriptor module.
 *
 * Owns every USB descriptor for the composite device (Audio + MSD + HID)
 * and the Harmony function-driver registration table. Both HID
 * personalities live here; APP_USB_SelectPersonality() must be called
 * once, after config load and BEFORE USB_DEVICE_Attach().
 */

#ifndef USB_DESCRIPTORS_H
#define USB_DESCRIPTORS_H

#include "usb/usb_device.h"
#include "app_config_store.h"

/* Interface numbers — identical in both personalities (hard requirement:
 * only the HID report descriptor and device PID may differ). */
#define APP_USB_IF_AUDIO_CONTROL    0
#define APP_USB_IF_AUDIO_STREAMING  1
#define APP_USB_IF_MSD              2
#define APP_USB_IF_HID              3

/* Endpoint numbers (address without direction bit). */
#define APP_USB_EP_AUDIO_ISO_OUT    1
#define APP_USB_EP_MSD_BULK         2
#define APP_USB_EP_HID_INT_IN       3

/* Function driver indexes within the registration table — the app modules
 * pass these to USB_DEVICE_*_EventHandlerSet etc. */
#define APP_USB_FUNC_INDEX_AUDIO    0
#define APP_USB_FUNC_INDEX_MSD      0   /* per-function-driver instance index */
#define APP_USB_FUNC_INDEX_HID      0

/* Identity. Distinct PID per HID personality is the chosen driver-cache
 * mitigation (see ARCHITECTURE.md). CROSS-CHECK: replace VID/PIDs before
 * distributing hardware — 0x04D8 is Microchip's VID. */
#define APP_USB_VID                 0x04D8
#define APP_USB_PID_KEYBOARD        0xEF70
#define APP_USB_PID_GAMEPAD         0xEF71

/* Referenced by initialization.c (MCC hook point 1, docs/MCC_SETUP.md). */
extern USB_DEVICE_MASTER_DESCRIPTOR gAppUsbMasterDescriptor;
extern USB_DEVICE_FUNCTION_REGISTRATION_TABLE gAppUsbFuncRegistrationTable[3];

/* Patches PID, HID report-descriptor length and HID function init for the
 * given mode. Call exactly once per boot, before attach. */
void APP_USB_SelectPersonality(APP_HID_MODE mode);

#endif /* USB_DESCRIPTORS_H */
