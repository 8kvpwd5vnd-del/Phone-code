/*
 * app_audio.c — 48 kHz / 16-bit / stereo playback.
 *
 * Pipeline: USB_DEVICE_AUDIO_Read() keeps the iso OUT endpoint fed from a
 * ring of eight 1 ms (192-byte) buffers; completed buffers are queued to
 * the WM8904 driver (I2S + DMA). Event handlers only move buffer state
 * and re-queue — no sample processing in event/ISR context.
 *
 * Rate mismatch (no feedback endpoint, adaptive-claimed EP): the ring
 * absorbs jitter; on true under/overrun the stream re-primes (brief
 * dropout). If soak tests show periodic resyncs, the fix is an async
 * feedback endpoint — see ARCHITECTURE.md Limitations.
 */

#include <string.h>
#include "definitions.h"
#include "usb/usb_device_audio_v1_0.h"
#include "app_audio.h"
#include "usb_descriptors.h"
#include "app_debug.h"

#define AUDIO_FRAME_BYTES   192u    /* 48 samples × 2 ch × 2 B            */
#define AUDIO_NUM_BUFFERS   8u
#define AUDIO_PRIME_LEVEL   2u      /* filled buffers before codec starts */

typedef enum { BUF_FREE, BUF_USB_QUEUED, BUF_FILLED, BUF_CODEC_QUEUED } BUF_STATE;

typedef struct
{
    BUF_STATE state;
    USB_DEVICE_AUDIO_TRANSFER_HANDLE usbHandle;
    DRV_WM8904_BUFFER_HANDLE codecHandle;
} AUDIO_BUFFER;

static AUDIO_BUFFER buffers[AUDIO_NUM_BUFFERS];
/* Sample storage kept separate so USB_ALIGN (coherent, aligned) applies to
 * the whole array as the stack/DMA requires. */
static uint8_t USB_ALIGN audioData[AUDIO_NUM_BUFFERS][AUDIO_FRAME_BYTES];

static bool configured;
static bool streaming;          /* alt setting 1 active                  */
static bool codecStarted;       /* prime level reached, writes flowing   */
static volatile bool needReprime;
static uint32_t nextCodecIndex; /* ring order for codec submission       */

static DRV_HANDLE codecHandle = DRV_HANDLE_INVALID;

/* Control-request scratch (device stack DMA access). */
static uint8_t  USB_ALIGN muteCur;
static int16_t  USB_ALIGN volumeCur;
static int16_t  USB_ALIGN volumeScratch;

#define VOLUME_MIN_1_256DB  ((int16_t)0xC400)   /* -60 dB */
#define VOLUME_MAX_1_256DB  ((int16_t)0x0000)   /*   0 dB */
#define VOLUME_RES_1_256DB  ((int16_t)0x0100)   /*   1 dB */

static void queueUsbRead(uint32_t i)
{
    buffers[i].state = BUF_USB_QUEUED;
    if (USB_DEVICE_AUDIO_Read(USB_DEVICE_AUDIO_INDEX_0,
                              &buffers[i].usbHandle,
                              APP_USB_IF_AUDIO_STREAMING,
                              audioData[i],
                              AUDIO_FRAME_BYTES) != USB_DEVICE_AUDIO_RESULT_OK)
    {
        buffers[i].state = BUF_FREE;
    }
}

static void queueCodecWrite(uint32_t i)
{
    buffers[i].state = BUF_CODEC_QUEUED;
    DRV_WM8904_BufferAddWrite(codecHandle, &buffers[i].codecHandle,
                              audioData[i], AUDIO_FRAME_BYTES);
    if (buffers[i].codecHandle == DRV_WM8904_BUFFER_HANDLE_INVALID)
    {
        buffers[i].state = BUF_FILLED;  /* retried on next completion */
    }
}

static uint32_t countState(BUF_STATE s)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < AUDIO_NUM_BUFFERS; i++)
    {
        if (buffers[i].state == s) n++;
    }
    return n;
}

static void streamStart(void)
{
    for (uint32_t i = 0; i < AUDIO_NUM_BUFFERS; i++)
    {
        buffers[i].state = BUF_FREE;
    }
    nextCodecIndex = 0;
    codecStarted   = false;
    streaming      = true;

    for (uint32_t i = 0; i < AUDIO_NUM_BUFFERS; i++)
    {
        queueUsbRead(i);
    }
    if (codecHandle != DRV_HANDLE_INVALID)
    {
        DRV_WM8904_MuteOff(codecHandle);
    }
}

static void streamStop(void)
{
    streaming    = false;
    codecStarted = false;
    if (codecHandle != DRV_HANDLE_INVALID)
    {
        DRV_WM8904_MuteOn(codecHandle);
    }
    /* The device layer cancels queued iso IRPs on alt-setting 0/reset;
     * remaining completions are dropped by handle lookup failure. */
    for (uint32_t i = 0; i < AUDIO_NUM_BUFFERS; i++)
    {
        buffers[i].state = BUF_FREE;
    }
}

static void codecBufferEventHandler(DRV_WM8904_BUFFER_EVENT event,
                                    DRV_WM8904_BUFFER_HANDLE handle,
                                    uintptr_t context)
{
    (void)context;

    if (event != DRV_WM8904_BUFFER_EVENT_COMPLETE)
    {
        return;
    }

    for (uint32_t i = 0; i < AUDIO_NUM_BUFFERS; i++)
    {
        if (buffers[i].state == BUF_CODEC_QUEUED && buffers[i].codecHandle == handle)
        {
            buffers[i].state = BUF_FREE;
            if (streaming)
            {
                queueUsbRead(i);
            }
            break;
        }
    }

    if (!streaming || !codecStarted)
    {
        return;
    }

    /* Feed the next filled buffer in ring order; underrun → re-prime. */
    if (buffers[nextCodecIndex].state == BUF_FILLED)
    {
        queueCodecWrite(nextCodecIndex);
        nextCodecIndex = (nextCodecIndex + 1u) % AUDIO_NUM_BUFFERS;
    }
    else
    {
        codecStarted = false;
        needReprime  = true;
    }
}

static void mapVolumeToCodec(void)
{
    if (codecHandle == DRV_HANDLE_INVALID)
    {
        return;
    }
    /* -60..0 dB (1/256 dB units) → driver 0..255 linear scale. */
    int32_t v = volumeCur;
    if (v < VOLUME_MIN_1_256DB) v = VOLUME_MIN_1_256DB;
    if (v > VOLUME_MAX_1_256DB) v = VOLUME_MAX_1_256DB;
    uint32_t scale = (uint32_t)((v - VOLUME_MIN_1_256DB) * 255
                                / (VOLUME_MAX_1_256DB - VOLUME_MIN_1_256DB));
    DRV_WM8904_VolumeSet(codecHandle, DRV_WM8904_CHANNEL_LEFT_RIGHT,
                         (uint8_t)scale);
}

/* CROSS-CHECK: event names/data structs per Harmony 3 usb_speaker demo;
 * align with your usb package. Control requests use the device-layer
 * control pipe (ControlReceive/ControlSend/ControlStatus). */
static USB_DEVICE_AUDIO_EVENT_RESPONSE audioEventHandler(
    USB_DEVICE_AUDIO_INDEX index, USB_DEVICE_AUDIO_EVENT event,
    void *eventData, uintptr_t context)
{
    (void)index; (void)context;

    switch (event)
    {
        case USB_DEVICE_AUDIO_EVENT_INTERFACE_SETTING_CHANGED:
        {
            USB_DEVICE_AUDIO_EVENT_DATA_INTERFACE_SETTING_CHANGED *d =
                (USB_DEVICE_AUDIO_EVENT_DATA_INTERFACE_SETTING_CHANGED *)eventData;
            if (d->interfaceNumber == APP_USB_IF_AUDIO_STREAMING)
            {
                if (d->interfaceAlternateSetting == 1)
                {
                    streamStart();
                }
                else
                {
                    streamStop();
                }
            }
            break;
        }

        case USB_DEVICE_AUDIO_EVENT_READ_COMPLETE:
        {
            USB_DEVICE_AUDIO_EVENT_DATA_READ_COMPLETE *d =
                (USB_DEVICE_AUDIO_EVENT_DATA_READ_COMPLETE *)eventData;

            for (uint32_t i = 0; i < AUDIO_NUM_BUFFERS; i++)
            {
                if (buffers[i].state == BUF_USB_QUEUED &&
                    buffers[i].usbHandle == d->handle)
                {
                    buffers[i].state = BUF_FILLED;
                    break;
                }
            }

            if (streaming && !codecStarted &&
                countState(BUF_FILLED) >= AUDIO_PRIME_LEVEL &&
                codecHandle != DRV_HANDLE_INVALID)
            {
                /* Start/restart: submit two filled buffers back to back so
                 * the codec DMA always has a successor queued. */
                codecStarted = true;
                for (uint32_t n = 0; n < AUDIO_PRIME_LEVEL; n++)
                {
                    while (buffers[nextCodecIndex].state != BUF_FILLED)
                    {
                        nextCodecIndex = (nextCodecIndex + 1u) % AUDIO_NUM_BUFFERS;
                    }
                    queueCodecWrite(nextCodecIndex);
                    nextCodecIndex = (nextCodecIndex + 1u) % AUDIO_NUM_BUFFERS;
                }
            }
            break;
        }

        /* --- Feature Unit control requests (mute byte, volume int16) --- */
        case USB_DEVICE_AUDIO_EVENT_CONTROL_SET_CUR:
        {
            USB_AUDIO_CONTROL_INTERFACE_REQUEST *req =
                (USB_AUDIO_CONTROL_INTERFACE_REQUEST *)eventData;
            USB_AUDIO_FEATURE_UNIT_CONTROL_REQUEST *fu =
                (USB_AUDIO_FEATURE_UNIT_CONTROL_REQUEST *)eventData;

            if (req->entityID == 2 &&
                fu->controlSelector == USB_AUDIO_MUTE_CONTROL)
            {
                USB_DEVICE_ControlReceive(USB_DEVICE_INDEX_0, &muteCur, 1);
            }
            else if (req->entityID == 2 &&
                     fu->controlSelector == USB_AUDIO_VOLUME_CONTROL)
            {
                USB_DEVICE_ControlReceive(USB_DEVICE_INDEX_0, &volumeCur, 2);
            }
            else
            {
                USB_DEVICE_ControlStatus(USB_DEVICE_INDEX_0,
                                         USB_DEVICE_CONTROL_STATUS_ERROR);
            }
            break;
        }

        case USB_DEVICE_AUDIO_EVENT_CONTROL_GET_CUR:
        {
            USB_AUDIO_FEATURE_UNIT_CONTROL_REQUEST *fu =
                (USB_AUDIO_FEATURE_UNIT_CONTROL_REQUEST *)eventData;
            if (fu->controlSelector == USB_AUDIO_MUTE_CONTROL)
            {
                USB_DEVICE_ControlSend(USB_DEVICE_INDEX_0, &muteCur, 1);
            }
            else if (fu->controlSelector == USB_AUDIO_VOLUME_CONTROL)
            {
                USB_DEVICE_ControlSend(USB_DEVICE_INDEX_0, &volumeCur, 2);
            }
            else
            {
                USB_DEVICE_ControlStatus(USB_DEVICE_INDEX_0,
                                         USB_DEVICE_CONTROL_STATUS_ERROR);
            }
            break;
        }

        case USB_DEVICE_AUDIO_EVENT_CONTROL_GET_MIN:
            volumeScratch = VOLUME_MIN_1_256DB;
            USB_DEVICE_ControlSend(USB_DEVICE_INDEX_0, &volumeScratch, 2);
            break;

        case USB_DEVICE_AUDIO_EVENT_CONTROL_GET_MAX:
            volumeScratch = VOLUME_MAX_1_256DB;
            USB_DEVICE_ControlSend(USB_DEVICE_INDEX_0, &volumeScratch, 2);
            break;

        case USB_DEVICE_AUDIO_EVENT_CONTROL_GET_RES:
            volumeScratch = VOLUME_RES_1_256DB;
            USB_DEVICE_ControlSend(USB_DEVICE_INDEX_0, &volumeScratch, 2);
            break;

        case USB_DEVICE_AUDIO_EVENT_CONTROL_TRANSFER_DATA_RECEIVED:
            USB_DEVICE_ControlStatus(USB_DEVICE_INDEX_0,
                                     USB_DEVICE_CONTROL_STATUS_OK);
            if (codecHandle != DRV_HANDLE_INVALID)
            {
                if (muteCur)
                {
                    DRV_WM8904_MuteOn(codecHandle);
                }
                else
                {
                    DRV_WM8904_MuteOff(codecHandle);
                }
                mapVolumeToCodec();
            }
            break;

        case USB_DEVICE_AUDIO_EVENT_CONTROL_TRANSFER_DATA_SENT:
            break;

        default:
            break;
    }
    return USB_DEVICE_AUDIO_EVENT_RESPONSE_NONE;
}

void APP_Audio_Init(void)
{
    configured  = false;
    streaming   = false;
    codecStarted = false;
    needReprime = false;
    muteCur     = 0;
    volumeCur   = (int16_t)0xE200;  /* ≈ -30 dB starting volume */
}

void APP_Audio_USBConfigured(void)
{
    USB_DEVICE_AUDIO_EventHandlerSet(USB_DEVICE_AUDIO_INDEX_0,
                                     audioEventHandler, 0);
    configured = true;
}

void APP_Audio_USBDeconfigured(void)
{
    configured = false;
    streamStop();
}

void APP_Audio_Task(void)
{
    /* Late codec bring-up: retry open until the driver is ready. Audio
     * stays silent but the device still enumerates (see error policy). */
    if (codecHandle == DRV_HANDLE_INVALID)
    {
        codecHandle = DRV_WM8904_Open(DRV_WM8904_INDEX_0, DRV_IO_INTENT_WRITE);
        if (codecHandle != DRV_HANDLE_INVALID)
        {
            DRV_WM8904_BufferEventHandlerSet(codecHandle,
                                             codecBufferEventHandler, 0);
            mapVolumeToCodec();
            APP_DEBUG_PRINT("AUD: codec open OK\r\n");
        }
        return;
    }

    if (needReprime && streaming)
    {
        needReprime = false;
        APP_DEBUG_PRINT("AUD: resync\r\n");
        /* Filled level rebuilds from USB completions; codec restarts via
         * the prime logic in READ_COMPLETE. */
    }
}
