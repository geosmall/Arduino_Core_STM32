/*
 * bf_flash.c — Betaflight's flash chip and flashfs start-up from this core's pins
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight fills flashConfig_t from its parameter group
 * (pgResetFn_flashConfig(), src/main/pg/flash.c, commit f97bdbcf5) and calls
 * flashInit(), then flashfsInit() (src/main/fc/init.c). Here the caller gives
 * the bus and pin.
 */

#include "BF_Flash.h"

#include "drivers/bus_spi_impl.h"

bool bfFlashSpiInit(SPI_TypeDef *instance, PinName cs, uint32_t maxClockHz)
{
    const spiDevice_e device = spiDeviceByInstance((const spiResource_t *)instance);
    // bfBusSpiInit() fills spiDevice[] for a bus it has set up
    if (device == SPIINVALID || spiDevice[device].dev == NULL) {
        return false;
    }

    flashConfig_t config = { 0 };
    config.spiDevice = SPI_DEV_TO_CFG(device);
    config.csTag = bfBusIoTag(cs);
    config.maxClockHz = maxClockHz;
    if (!config.csTag || !IOGetByTag(config.csTag)) {
        return false;
    }

    if (!flashInit(&config)) {
        return false;
    }
    // The board may have restarted while the chip was programming or erasing
    if (!flashWaitForReady()) {
        return false;
    }
    flashfsInit();
    return flashfsIsSupported();
}
