/*
 * pg/sdio.h — BF_SDCard stand-in for Betaflight's SDIO parameter groups
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight's sdioConfig_t and sdioPinConfig_t (src/main/pg/sdio.h, commit
 * f97bdbcf5) without the parameter group system: arduino/bf_sdcard.c holds
 * the values.
 */

#pragma once

#include "drivers/io_types.h"

typedef struct sdioConfig_s {
    uint8_t clockBypass;
    uint8_t useCache;
    uint8_t use4BitWidth;
    int8_t dmaopt;
    uint8_t device;
} sdioConfig_t;

typedef struct sdioPinConfig_s {
    ioTag_t CKPin;
    ioTag_t CMDPin;
    ioTag_t D0Pin;
    ioTag_t D1Pin;
    ioTag_t D2Pin;
    ioTag_t D3Pin;
} sdioPinConfig_t;

const sdioConfig_t *sdioConfig(void);
const sdioPinConfig_t *sdioPinConfig(void);
