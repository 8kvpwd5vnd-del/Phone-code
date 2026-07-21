/*
 * app_msd.h — mass-storage glue.
 *
 * The MSD function driver + DRV_MEMORY (over NVM) do the heavy lifting;
 * this module owns the LUN init data and the flash-resident FAT12 image.
 */

#ifndef APP_MSD_H
#define APP_MSD_H

#include <stdint.h>
#include "usb/usb_device_msd.h"

/* Flash region backing the volume — must match DRV_MEMORY media config in
 * MCC (docs/MCC_SETUP.md step 7) and tools/make_msd_image.py. */
#define APP_MSD_VOLUME_ADDR   0x9D180000u
#define APP_MSD_VOLUME_SIZE   (256u * 1024u)
#define APP_MSD_SECTOR_SIZE   512u
#define APP_MSD_SECTOR_COUNT  (APP_MSD_VOLUME_SIZE / APP_MSD_SECTOR_SIZE)

/* Initial volume content, linked at APP_MSD_VOLUME_ADDR (generated file
 * firmware/msd_image/msd_image.c). */
extern const uint8_t gAppMsdImage[APP_MSD_VOLUME_SIZE];

/* Referenced by the function registration table in usb_descriptors.c. */
extern const USB_DEVICE_MSD_INIT gAppMsdInit;

#endif /* APP_MSD_H */
