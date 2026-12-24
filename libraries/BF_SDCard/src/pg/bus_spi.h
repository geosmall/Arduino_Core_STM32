/*
 * pg/bus_spi.h — BF_SDCard stand-in for Betaflight's SPI pin parameter group
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The SD driver's interface names spiPinConfig_t (src/main/pg/bus_spi.h,
 * commit f97bdbcf5); its SPI init ignores the value. The type only: SPI pins
 * come from BoardConfig (bfBusSpiInit()).
 */

#pragma once

#include "drivers/io_types.h"

typedef struct spiPinConfig_s {
    ioTag_t ioTagSck;
    ioTag_t ioTagMiso;
    ioTag_t ioTagMosi;
    int8_t txDmaopt;
    int8_t rxDmaopt;
} spiPinConfig_t;
