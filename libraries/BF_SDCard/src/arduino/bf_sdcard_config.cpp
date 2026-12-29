/*
 * bf_sdcard_config.cpp — the SD card started from a board's StorageConfig
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "BF_SDCard.h"

#include "targets/config/ConfigTypes.h"

bool bfSdCardInit(const BoardConfig::StorageConfig &config)
{
    const PinName detect = config.detect_pin.toPinName();

    switch (config.backend_type) {
    case StorageBackend::BF_SDCARD:
        return bfBusSpiInit(config.instance, config.mosi_pin.toPinName(), config.miso_pin.toPinName(),
                            config.sclk_pin.toPinName()) &&
               bfSdCardSpiInit(config.instance, config.cs_pin.toPinName(), detect, config.detect_inverted, 0);
#ifdef USE_SDCARD_SDIO
    case StorageBackend::BF_SDCARD_SDMMC:
        return bfSdCardSdioInit(detect, config.detect_inverted);
#endif
    default:
        return false;
    }
}

#ifdef USE_USB_MSC
bool bfMscStart(const BoardConfig::StorageConfig &config)
{
    // afatfs_init(), called in here, only sets asyncfatfs's state: without afatfs_poll()
    // it does nothing to the card
    if (!bfSdCardInit(config)) {
        return false;
    }
    spiInitBusDMA();   // nothing to do for a card on SDMMC

    const uint32_t startMs = millis();
    while (!sdcard_poll()) {
        if (!sdcard_isFunctional() || millis() - startMs > 5000) {
            return false;
        }
    }

    USBD_MSC_StorageType *storage = &USBD_MSC_MICRO_SD_SPI_fops;
#ifdef USE_SDCARD_SDIO
    if (config.backend_type == StorageBackend::BF_SDCARD_SDMMC) {
        storage = &USBD_MSC_MICRO_SDIO_fops;
    }
#endif
    return mscStart(storage) == 0;
}
#endif
