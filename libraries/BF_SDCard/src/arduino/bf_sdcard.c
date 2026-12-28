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
#ifdef USE_SDCARD_SDIO
#include "drivers/sdio.h"
#include "pg/sdio.h"
#endif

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

#ifdef USE_SDCARD_SDIO

/* SDMMC1, 4-bit. The pins are fixed: Betaflight's table (sdio_h7xx.c) has one
 * pin for each SDMMC1 signal. useCache is on, unlike Betaflight's default: log
 * blocks go to the card 16 to a command (sdcard_sdio_baremetal.c); 0 writes them
 * one at a time.
 */
static const sdioConfig_t sdioCfg = {
    .clockBypass = 0,
    .useCache = 1,
    .use4BitWidth = 1,
    .dmaopt = -1,
    .device = SDIO_DEV_TO_CFG(SDIODEV_1),
};

const sdioConfig_t *sdioConfig(void)
{
    return &sdioCfg;
}

const sdioPinConfig_t *sdioPinConfig(void)
{
    static sdioPinConfig_t pins;

    pins.CKPin = bfBusIoTag(PC_12);
    pins.CMDPin = bfBusIoTag(PD_2);
    pins.D0Pin = bfBusIoTag(PC_8);
    pins.D1Pin = bfBusIoTag(PC_9);
    pins.D2Pin = bfBusIoTag(PC_10);
    pins.D3Pin = bfBusIoTag(PC_11);
    return &pins;
}

// Defined by the H7 linker scripts that have the DMA_RW_AXI section
extern uint8_t _edma_rw_axi;

bool bfSdCardSdioInit(PinName detect, bool detectInverted)
{
    // Fail the link, not the transfers, on a linker script without the section
    // (as bfBusIoInit() does for DMA_DATA)
    __asm__ volatile ("" : : "r" (&_edma_rw_axi));

    bfBusIoInit();

    sdcardConfig_t config = { 0 };
    config.cardDetectTag = bfBusIoTag(detect);
    config.cardDetectInverted = detectInverted;
    config.mode = SDCARD_MODE_SDIO;
    if (config.cardDetectTag && !IOGetByTag(config.cardDetectTag)) {
        return false;
    }

    // Betaflight's order: fc/init.c:607-610, then sdCardAndFSInit()
    sdioPinConfigure();
    sdioInitialize();
    sdcard_init(&config);
    afatfs_init();
    return true;
}

#endif // USE_SDCARD_SDIO
