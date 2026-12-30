/*
 * pg/flash.h — BF_Flash stand-in for Betaflight's flash parameter group
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight keeps flashConfig_t in a parameter group (src/main/pg/flash.h,
 * commit f97bdbcf5). Parameter groups are not ported: the caller fills the
 * config (bfFlashSpiInit()) and flashInit() takes it as an argument, as it does
 * in Betaflight. The type is Betaflight's with one field added.
 */

#pragma once

#include <stdint.h>

#include "drivers/io_types.h"

typedef struct flashConfig_s {
    ioTag_t csTag;
    uint8_t spiDevice;
    uint8_t quadSpiDevice;
    uint8_t octoSpiDevice;
    // Not in Betaflight: the board's cap on the SPI clock, 0 for the chip's limits
    uint32_t maxClockHz;
} flashConfig_t;
