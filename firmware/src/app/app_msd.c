/*
 * app_msd.c — MSD LUN configuration over DRV_MEMORY/NVM.
 *
 * CROSS-CHECK (#1 in ARCHITECTURE.md): USB_DEVICE_MSD_MEDIA_INIT_DATA
 * field order/names shift between Harmony usb releases. This block follows
 * the msd_basic demo pattern; diff against a generated msd_basic from YOUR
 * usb package version before first build.
 */

#include "definitions.h"
#include "app_msd.h"

static uint8_t USB_ALIGN sectorBuffer[APP_MSD_SECTOR_SIZE];

static USB_DEVICE_MSD_MEDIA_INIT_DATA USB_ALIGN msdMediaInit[1] =
{
    {
        DRV_MEMORY_INDEX_0,             /* memory driver instance         */
        APP_MSD_SECTOR_SIZE,            /* block size                     */
        sectorBuffer,                   /* sector working buffer          */
        NULL,                           /* no vendor buffer               */
        0,                              /* vendor buffer size             */
        {
            /* SCSI INQUIRY response: direct access, removable, SPC-2 */
            0x00, 0x80, 0x04, 0x02, 0x1F, 0x00, 0x00, 0x00,
            "PHONECD ",                 /* T10 vendor id, 8 chars         */
            "Phone-Code Drive",         /* product id, 16 chars           */
            "1.00"                      /* revision, 4 chars              */
        },
        {
            DRV_MEMORY_IsAttached,
            DRV_MEMORY_Open,
            DRV_MEMORY_Close,
            DRV_MEMORY_GeometryGet,
            DRV_MEMORY_AsyncRead,
            DRV_MEMORY_AsyncEraseWrite,
            DRV_MEMORY_IsWriteProtected,
            DRV_MEMORY_TransferHandlerSet,
            NULL
        }
    }
};

const USB_DEVICE_MSD_INIT gAppMsdInit =
{
    1,              /* one LUN */
    msdMediaInit
};
