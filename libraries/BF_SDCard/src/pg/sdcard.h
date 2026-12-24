/*
 * pg/sdcard.h — BF_SDCard stand-in for Betaflight's SD card parameter group
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight keeps sdcardConfig_t in a parameter group (src/main/pg/sdcard.h,
 * commit f97bdbcf5). Parameter groups are not ported: the caller fills the
 * config (bfSdCardSpiInit()) and sdcard_init() takes it as an argument, as it
 * does in Betaflight. The type is Betaflight's with one field added.
 */

#pragma once

#include "drivers/io.h"

typedef enum {
    SDCARD_MODE_NONE = 0,
    SDCARD_MODE_SPI,
    SDCARD_MODE_SDIO
} sdcardMode_e;

typedef struct sdcardConfig_s {
    int8_t  device;
    ioTag_t cardDetectTag;
    ioTag_t chipSelectTag;
    uint8_t cardDetectInverted;
    sdcardMode_e mode;
    // Not in Betaflight: the board's cap on the SPI clock, 0 for Betaflight's 25 MHz
    uint32_t maxClockHz;
} sdcardConfig_t;
