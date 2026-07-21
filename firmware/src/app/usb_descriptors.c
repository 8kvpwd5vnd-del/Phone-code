/*
 * usb_descriptors.c — all USB descriptors + Harmony registration tables.
 *
 * Layout (single configuration, 4 interfaces, full speed):
 *   IF0 Audio Control (UAC1)            — no endpoints
 *   IF1 Audio Streaming alt0/alt1       — EP1 OUT iso 192B @1ms
 *   IF2 Mass Storage (BOT/SCSI)         — EP2 OUT + EP2 IN bulk 64B
 *   IF3 HID (keyboard OR gamepad)       — EP3 IN interrupt 8B @10ms
 *
 * The keyboard/gamepad difference is confined to: device PID, the HID
 * class descriptor's wDescriptorLength, and the HID function init struct.
 * APP_USB_SelectPersonality() patches those in RAM before attach.
 */

#include <string.h>
#include "usb/usb_device_audio_v1_0.h"
#include "usb/usb_device_msd.h"
#include "usb/usb_device_hid.h"
#include "usb_descriptors.h"
#include "app_msd.h"

/* ---------------- HID report descriptors ---------------- */

/* Standard 63-byte boot-keyboard report: 8 modifier bits, reserved byte,
 * 5 LED out bits + 3 pad, 6 keycodes. */
static const uint8_t hidReportKeyboard[63] = {
    0x05, 0x01,       /* Usage Page (Generic Desktop)       */
    0x09, 0x06,       /* Usage (Keyboard)                   */
    0xA1, 0x01,       /* Collection (Application)           */
    0x05, 0x07,       /*   Usage Page (Key Codes)           */
    0x19, 0xE0,       /*   Usage Min (LeftControl)          */
    0x29, 0xE7,       /*   Usage Max (Right GUI)            */
    0x15, 0x00,       /*   Logical Min (0)                  */
    0x25, 0x01,       /*   Logical Max (1)                  */
    0x75, 0x01,       /*   Report Size (1)                  */
    0x95, 0x08,       /*   Report Count (8)                 */
    0x81, 0x02,       /*   Input (Data, Var, Abs) modifiers */
    0x95, 0x01,       /*   Report Count (1)                 */
    0x75, 0x08,       /*   Report Size (8)                  */
    0x81, 0x01,       /*   Input (Const) reserved byte      */
    0x95, 0x05,       /*   Report Count (5)                 */
    0x75, 0x01,       /*   Report Size (1)                  */
    0x05, 0x08,       /*   Usage Page (LEDs)                */
    0x19, 0x01,       /*   Usage Min (Num Lock)             */
    0x29, 0x05,       /*   Usage Max (Kana)                 */
    0x91, 0x02,       /*   Output (Data, Var, Abs) LEDs     */
    0x95, 0x01,       /*   Report Count (1)                 */
    0x75, 0x03,       /*   Report Size (3)                  */
    0x91, 0x01,       /*   Output (Const) LED pad           */
    0x95, 0x06,       /*   Report Count (6)                 */
    0x75, 0x08,       /*   Report Size (8)                  */
    0x15, 0x00,       /*   Logical Min (0)                  */
    0x25, 0x65,       /*   Logical Max (101)                */
    0x05, 0x07,       /*   Usage Page (Key Codes)           */
    0x19, 0x00,       /*   Usage Min (0)                    */
    0x29, 0x65,       /*   Usage Max (101)                  */
    0x81, 0x00,       /*   Input (Data, Array) 6 keys       */
    0xC0              /* End Collection                     */
};

/* 32-byte one-button gamepad report: 1 button bit + 7 pad bits. */
static const uint8_t hidReportGamepad[32] = {
    0x05, 0x01,       /* Usage Page (Generic Desktop)  */
    0x09, 0x05,       /* Usage (Game Pad)              */
    0xA1, 0x01,       /* Collection (Application)      */
    0xA1, 0x00,       /*   Collection (Physical)       */
    0x05, 0x09,       /*     Usage Page (Buttons)      */
    0x19, 0x01,       /*     Usage Min (Button 1)      */
    0x29, 0x01,       /*     Usage Max (Button 1)      */
    0x15, 0x00,       /*     Logical Min (0)           */
    0x25, 0x01,       /*     Logical Max (1)           */
    0x95, 0x01,       /*     Report Count (1)          */
    0x75, 0x01,       /*     Report Size (1)           */
    0x81, 0x02,       /*     Input (Data, Var, Abs)    */
    0x95, 0x01,       /*     Report Count (1)          */
    0x75, 0x07,       /*     Report Size (7)           */
    0x81, 0x03,       /*     Input (Const) pad         */
    0xC0,             /*   End Collection              */
    0xC0              /* End Collection                */
};

/* ---------------- Function driver init data ---------------- */

static const USB_DEVICE_AUDIO_INIT audioInit = {
    .queueSizeRead  = 8,
    .queueSizeWrite = 0
};

/* Two HID inits; the registration table points at one of them. Non-const
 * report-descriptor pointers per the Harmony struct. */
static USB_DEVICE_HID_INIT hidInitKeyboard = {
    .hidReportDescriptorSize = sizeof(hidReportKeyboard),
    .hidReportDescriptor     = (void *)hidReportKeyboard,
    .queueSizeReportReceive  = 1,
    .queueSizeReportSend     = 1
};

static USB_DEVICE_HID_INIT hidInitGamepad = {
    .hidReportDescriptorSize = sizeof(hidReportGamepad),
    .hidReportDescriptor     = (void *)hidReportGamepad,
    .queueSizeReportReceive  = 1,
    .queueSizeReportSend     = 1
};

/* ---------------- Device descriptor (RAM: PID is patched) ------------- */

static uint8_t deviceDescriptor[18] = {
    0x12,                   /* bLength              */
    USB_DESCRIPTOR_DEVICE,  /* bDescriptorType      */
    0x00, 0x02,             /* bcdUSB 2.00          */
    0xEF,                   /* bDeviceClass: misc   */
    0x02,                   /* bDeviceSubClass      */
    0x01,                   /* bDeviceProtocol: IAD */
    64,                     /* bMaxPacketSize0      */
    0xD8, 0x04,             /* idVendor             */
    0x70, 0xEF,             /* idProduct  [8..9]=VID [10..11]=PID */
    0x00, 0x01,             /* bcdDevice 1.00       */
    1,                      /* iManufacturer        */
    2,                      /* iProduct             */
    3,                      /* iSerialNumber        */
    1                       /* bNumConfigurations   */
};
#define DEVDESC_PID_OFFSET 10

/* ---------------- Configuration descriptor (RAM: HID len patched) ----- */

#define CFGDESC_TOTAL_LEN 167
/* Offset of wDescriptorLength inside the HID class descriptor: 142 (IF3
 * interface desc) + 9 + 7 = byte 158. Keep in sync with the table below. */
#define CFGDESC_HID_REPORT_LEN_OFFSET 158

static uint8_t configDescriptor[CFGDESC_TOTAL_LEN] = {
    /* --- Configuration --- */
    0x09, USB_DESCRIPTOR_CONFIGURATION,
    (uint8_t)(CFGDESC_TOTAL_LEN & 0xFF), (uint8_t)(CFGDESC_TOTAL_LEN >> 8),
    4,          /* bNumInterfaces */
    1,          /* bConfigurationValue */
    0,          /* iConfiguration */
    0x80,       /* bmAttributes: bus powered */
    250,        /* bMaxPower: 500 mA (codec + flash writes) */

    /* --- IAD: interfaces 0..1 = audio function --- */
    0x08, 0x0B, 0x00, 0x02, 0x01, 0x01, 0x00, 0x00,

    /* --- IF0: Audio Control --- */
    0x09, USB_DESCRIPTOR_INTERFACE, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00, 0x00,
    /* AC header: bcdADC 1.00, wTotalLength 41, 1 streaming IF (#1) */
    0x09, 0x24, 0x01, 0x00, 0x01, 0x29, 0x00, 0x01, 0x01,
    /* Input Terminal 1: USB streaming, 2ch (L,R) */
    0x0C, 0x24, 0x02, 0x01, 0x01, 0x01, 0x00, 0x02, 0x03, 0x00, 0x00, 0x00,
    /* Feature Unit 2 <- 1: master mute+volume */
    0x0B, 0x24, 0x06, 0x02, 0x01, 0x01, 0x03, 0x00, 0x00, 0x00, 0x00,
    /* Output Terminal 3 <- 2: speaker */
    0x09, 0x24, 0x03, 0x03, 0x01, 0x03, 0x00, 0x02, 0x00,

    /* --- IF1 alt0: Audio Streaming, zero-bandwidth --- */
    0x09, USB_DESCRIPTOR_INTERFACE, 0x01, 0x00, 0x00, 0x01, 0x02, 0x00, 0x00,
    /* --- IF1 alt1: Audio Streaming, operational --- */
    0x09, USB_DESCRIPTOR_INTERFACE, 0x01, 0x01, 0x01, 0x01, 0x02, 0x00, 0x00,
    /* AS general: terminal link 1, delay 1, PCM */
    0x07, 0x24, 0x01, 0x01, 0x01, 0x01, 0x00,
    /* Format Type I: 2ch, 2B subframe, 16 bit, 1 rate: 48000 */
    0x0B, 0x24, 0x02, 0x01, 0x02, 0x02, 0x10, 0x01, 0x80, 0xBB, 0x00,
    /* EP1 OUT iso adaptive, 192B, 1ms (audio-style 9-byte EP descriptor) */
    0x09, USB_DESCRIPTOR_ENDPOINT, 0x01, 0x09, 0xC0, 0x00, 0x01, 0x00, 0x00,
    /* CS iso EP general: no controls */
    0x07, 0x25, 0x01, 0x00, 0x00, 0x00, 0x00,

    /* --- IF2: Mass Storage, SCSI transparent, BOT --- */
    0x09, USB_DESCRIPTOR_INTERFACE, 0x02, 0x00, 0x02, 0x08, 0x06, 0x50, 0x00,
    0x07, USB_DESCRIPTOR_ENDPOINT, 0x02, 0x02, 0x40, 0x00, 0x00, /* EP2 OUT */
    0x07, USB_DESCRIPTOR_ENDPOINT, 0x82, 0x02, 0x40, 0x00, 0x00, /* EP2 IN  */

    /* --- IF3: HID --- */
    0x09, USB_DESCRIPTOR_INTERFACE, 0x03, 0x00, 0x01, 0x03, 0x00, 0x00, 0x00,
    /* HID class descriptor: bcdHID 1.11, 1 report descriptor,
     * wDescriptorLength patched per personality (offset 158) */
    0x09, 0x21, 0x11, 0x01, 0x00, 0x01, 0x22,
    sizeof(hidReportKeyboard), 0x00,
    /* EP3 IN interrupt, 8B, 10ms */
    0x07, USB_DESCRIPTOR_ENDPOINT, 0x83, 0x03, 0x08, 0x00, 0x0A
};

static uint8_t *configDescriptorTable[1] = { configDescriptor };

/* ---------------- String descriptors ---------------- */

static const struct { uint8_t bLength; uint8_t bDscType; uint16_t str[1]; }
sd000 = { sizeof(sd000), USB_DESCRIPTOR_STRING, { 0x0409 } };

static const struct { uint8_t bLength; uint8_t bDscType; uint16_t str[18]; }
sd001 = { sizeof(sd001), USB_DESCRIPTOR_STRING,
    { 'P','h','o','n','e','-','C','o','d','e',' ','P','r','o','j','e','c','t' } };

static const struct { uint8_t bLength; uint8_t bDscType; uint16_t str[22]; }
sd002 = { sizeof(sd002), USB_DESCRIPTOR_STRING,
    { 'P','h','o','n','e','-','C','o','d','e',' ','M','u','l','t','i','D','e','v','i','c','e' } };

static const struct { uint8_t bLength; uint8_t bDscType; uint16_t str[8]; }
sd003 = { sizeof(sd003), USB_DESCRIPTOR_STRING,
    { 'P','C','0','0','0','0','0','1' } };

static USB_DEVICE_STRING_DESCRIPTORS_TABLE stringDescriptorTable[4] = {
    (const uint8_t *)&sd000,
    (const uint8_t *)&sd001,
    (const uint8_t *)&sd002,
    (const uint8_t *)&sd003
};

/* ---------------- Registration + master tables ---------------- */

/* Order defines interface ownership: audio (IF0-1), MSD (IF2), HID (IF3).
 * CROSS-CHECK: field order matches Harmony 3 usb release demos; if your
 * usb package differs, align with a generated composite demo. */
USB_DEVICE_FUNCTION_REGISTRATION_TABLE gAppUsbFuncRegistrationTable[3] = {
    {
        .configurationValue = 1,
        .interfaceNumber    = APP_USB_IF_AUDIO_CONTROL,
        .speed              = USB_SPEED_FULL,
        .numberOfInterfaces = 2,
        .funcDriverIndex    = 0,
        .driver             = (void *)USB_DEVICE_AUDIO_FUNCTION_DRIVER,
        .funcDriverInit     = (void *)&audioInit
    },
    {
        .configurationValue = 1,
        .interfaceNumber    = APP_USB_IF_MSD,
        .speed              = USB_SPEED_FULL,
        .numberOfInterfaces = 1,
        .funcDriverIndex    = 0,
        .driver             = (void *)USB_DEVICE_MSD_FUNCTION_DRIVER,
        .funcDriverInit     = (void *)&gAppMsdInit
    },
    {
        .configurationValue = 1,
        .interfaceNumber    = APP_USB_IF_HID,
        .speed              = USB_SPEED_FULL,
        .numberOfInterfaces = 1,
        .funcDriverIndex    = 0,
        .driver             = (void *)USB_DEVICE_HID_FUNCTION_DRIVER,
        .funcDriverInit     = (void *)&hidInitKeyboard
    }
};
#define FUNC_TABLE_HID_ENTRY 2

USB_DEVICE_MASTER_DESCRIPTOR gAppUsbMasterDescriptor = {
    deviceDescriptor,
    1,
    (USB_DEVICE_CONFIGURATION_DESCRIPTORS_TABLE)configDescriptorTable,
    NULL,   /* no high-speed device descriptor (FS only) */
    0,
    NULL,   /* no high-speed configuration table */
    4,
    stringDescriptorTable,
    NULL,   /* no full-speed device qualifier */
    NULL    /* no high-speed device qualifier */
};

void APP_USB_SelectPersonality(APP_HID_MODE mode)
{
    if (mode == APP_HID_MODE_GAMEPAD)
    {
        deviceDescriptor[DEVDESC_PID_OFFSET]     = (uint8_t)(APP_USB_PID_GAMEPAD & 0xFF);
        deviceDescriptor[DEVDESC_PID_OFFSET + 1] = (uint8_t)(APP_USB_PID_GAMEPAD >> 8);
        configDescriptor[CFGDESC_HID_REPORT_LEN_OFFSET]     = sizeof(hidReportGamepad);
        configDescriptor[CFGDESC_HID_REPORT_LEN_OFFSET + 1] = 0x00;
        gAppUsbFuncRegistrationTable[FUNC_TABLE_HID_ENTRY].funcDriverInit =
            (void *)&hidInitGamepad;
    }
    else
    {
        deviceDescriptor[DEVDESC_PID_OFFSET]     = (uint8_t)(APP_USB_PID_KEYBOARD & 0xFF);
        deviceDescriptor[DEVDESC_PID_OFFSET + 1] = (uint8_t)(APP_USB_PID_KEYBOARD >> 8);
        configDescriptor[CFGDESC_HID_REPORT_LEN_OFFSET]     = sizeof(hidReportKeyboard);
        configDescriptor[CFGDESC_HID_REPORT_LEN_OFFSET + 1] = 0x00;
        gAppUsbFuncRegistrationTable[FUNC_TABLE_HID_ENTRY].funcDriverInit =
            (void *)&hidInitKeyboard;
    }
}
