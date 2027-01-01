/*
 * BF_Bus.h — Betaflight's SPI bus layer, with DMA, for this core
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight's generic bus layer (drivers/bus.c, bus_spi.c), its STM32 LL SPI
 * driver (platform/STM32/bus_spi_ll.c, platform/common/stm32/bus_spi_hw.c)
 * and the IO, DMA and RCC layers under them, from Betaflight commit
 * f97bdbcf5, with only the SPI bus type compiled in. The Betaflight API is
 * used as it is (spiSetBusInstance(), spiSequence(), spiReadRegBuf(), ...);
 * this header adds the set-up from this core's pins.
 *
 * Order, as in Betaflight's init: bfBusSpiInit() for the bus, then for each
 * device spiSetBusInstance() and its chip select (IOGetByTag(bfBusIoTag()),
 * IOInit(), IOConfigGPIO(SPI_IO_CS_CFG), IOHi()), then spiInitBusDMA() once.
 * With DShot motors, their Init() comes before spiInitBusDMA(): it takes the
 * first free DMA channels, and a motor whose channel is gone has no output.
 */

#pragma once

#include "PinNames.h"

#ifdef __cplusplus
extern "C" {
#endif

#include "platform.h"

#include "drivers/bus.h"
#include "drivers/bus_spi.h"
#include "drivers/io.h"
#include "drivers/resource.h"

// Betaflight's IO records, and on the H7 the MPU read-back for DMA_DATA. Once per
// start, whatever the number of calls; bfBusSpiInit() calls it.
void bfBusIoInit(void);

// Set up an SPI bus from its pins. False if the instance, a pin, or a pin's
// alternate function for that instance is not available; true again for the
// same pins on a bus already set up.
bool bfBusSpiInit(SPI_TypeDef *instance, PinName mosi, PinName miso, PinName sck);

// Betaflight's tag for a pin (IO_TAG_NONE for NC)
ioTag_t bfBusIoTag(PinName pin);

// The failureMode_e a ported driver last passed to failureMode() (Betaflight
// flashes the LEDs and resets there), or -1 if none; clears it.
int bfFailureModeTake(void);

#ifdef __cplusplus
}
#endif
