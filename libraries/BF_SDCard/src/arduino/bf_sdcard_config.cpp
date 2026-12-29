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
