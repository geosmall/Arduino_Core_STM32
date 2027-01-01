/*
 * bf_flash_config.cpp — the flash chip started from a board's StorageConfig
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#include "BF_Flash.h"

#include "targets/config/ConfigTypes.h"

bool bfFlashInit(const BoardConfig::StorageConfig &config)
{
    return config.backend_type == StorageBackend::BF_FLASH &&
           bfBusSpiInit(config.instance, config.mosi_pin.toPinName(), config.miso_pin.toPinName(),
                        config.sclk_pin.toPinName()) &&
           bfFlashSpiInit(config.instance, config.cs_pin.toPinName(), 0);
}
