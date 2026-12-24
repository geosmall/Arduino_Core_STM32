/*
 * bf_sdcard.c — Betaflight's SD card start-up from this core's pins
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight fills sdcardConfig_t from its parameter group
 * (pgResetFn_sdcardConfig(), src/main/pg/sdcard.c, commit f97bdbcf5) and calls
 * sdcard_init() and afatfs_init() (sdCardAndFSInit(), src/main/fc/init.c).
 * Here the caller gives the bus and pins.
 */

#include "BF_SDCard.h"

#include "drivers/bus_spi_impl.h"

bool bfSdCardSpiInit(SPI_TypeDef *instance, PinName cs, PinName detect, bool detectInverted,
                     uint32_t maxClockHz)
{
    const spiDevice_e device = spiDeviceByInstance((const spiResource_t *)instance);
    // bfBusSpiInit() fills spiDevice[] for a bus it has set up
    if (device == SPIINVALID || spiDevice[device].dev == NULL) {
        return false;
    }

    sdcardConfig_t config = { 0 };
    config.device = SPI_DEV_TO_CFG(device);
    config.chipSelectTag = bfBusIoTag(cs);
    config.cardDetectTag = bfBusIoTag(detect);
    config.cardDetectInverted = detectInverted;
    config.mode = SDCARD_MODE_SPI;
    config.maxClockHz = maxClockHz;

    if (!config.chipSelectTag || !IOGetByTag(config.chipSelectTag) ||
        (config.cardDetectTag && !IOGetByTag(config.cardDetectTag))) {
        return false;
    }

    sdcard_init(&config);
    afatfs_init();
    return true;
}
