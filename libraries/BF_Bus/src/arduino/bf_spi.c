/*
 * bf_spi.c — Betaflight's SPI bus set up from this core's pins
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight fills spiDevice[] from its parameter groups and its per-MCU pin
 * table (spiPinConfigure(), src/platform/common/stm32/bus_spi_pinconfig.c,
 * commit f97bdbcf5). Here the pins come from the caller (BoardConfig) and the
 * alternate function from the core's pin map, matched on pin and instance
 * (pinmap_function_for_peripheral()); the instance gives the bus device
 * through Betaflight's own spiDeviceByInstance().
 */

#include "BF_Bus.h"

#include "drivers/bus_spi_impl.h"
#include "drivers/io_impl.h"
#include "platform/rcc.h"

#include "stm32/PeripheralPins.h"
#include "stm32/pinmap.h"

// Betaflight resource.c:25-26; the rest of resource.c serves its CLI only
const resourceOwner_t resourceOwnerInvalid = { .owner = OWNER_INVALID, .index = 0 };
const resourceOwner_t resourceOwnerFree    = { .owner = OWNER_FREE,    .index = 0 };

ioTag_t bfBusIoTag(PinName pin)
{
    if (pin == NC) {
        return IO_TAG_NONE;
    }
    return DEFIO_TAG_MAKE(STM_PORT(pin), STM_PIN(pin));
}

// Betaflight bus_spi_pinconfig.c, STM32F4 and STM32F7 spiHardware[] .rcc entries (the same on both)
static rccPeriphTag_t spiRcc(const SPI_TypeDef *instance)
{
#ifdef SPI1
    if (instance == SPI1) {
        return RCC_APB2(SPI1);
    }
#endif
#ifdef SPI2
    if (instance == SPI2) {
        return RCC_APB1(SPI2);
    }
#endif
#ifdef SPI3
    if (instance == SPI3) {
        return RCC_APB1(SPI3);
    }
#endif
#ifdef SPI4
    if (instance == SPI4) {
        return RCC_APB2(SPI4);
    }
#endif
    return 0;
}

// The pin's IO record and its alternate function for this instance; false if either is missing
static bool spiPin(PinName pin, SPI_TypeDef *instance, const PinMap *map, ioTag_t *tag, uint8_t *af)
{
    const uint32_t function = pinmap_function_for_peripheral(pin, instance, map);

    if (function == (uint32_t)NC) {
        return false;
    }
    *tag = bfBusIoTag(pin);
    if (!IOGetByTag(*tag)) {
        return false;
    }
    *af = STM_PIN_AFNUM(function);
    return true;
}

#if defined(STM32F7)
// Defined by the core's F7 linker scripts with the DTCM sections DMA_DATA uses
extern uint8_t _efastram_bss;
#endif

bool bfBusSpiInit(SPI_TypeDef *instance, PinName mosi, PinName miso, PinName sck)
{
    static bool ioInitialised = false;

#if defined(STM32F7)
    /* Fail the link, not the transfers, on a linker script without the DTCM
     * sections: there DMA_DATA would land in a section the startup code never
     * initialises. The reference sits in code every user runs, so the linker
     * cannot discard it.
     */
    __asm__ volatile ("" : : "r" (&_efastram_bss));
#endif

    if (!ioInitialised) {
        IOInitGlobal();
        ioInitialised = true;
    }

    const spiDevice_e device = spiDeviceByInstance((const spiResource_t *)instance);
    if (device == SPIINVALID) {
        return false;
    }

    spiDevice_t *spi = &spiDevice[device];
    if (spi->dev) {
        // Already set up: the same pins again are fine, anything else is refused
        return spi->dev == (spiResource_t *)instance && spi->mosi == bfBusIoTag(mosi) &&
               spi->miso == bfBusIoTag(miso) && spi->sck == bfBusIoTag(sck);
    }

    spiDevice_t cfg = { 0 };
    if (!spiPin(mosi, instance, PinMap_SPI_MOSI, &cfg.mosi, &cfg.mosiAF) ||
        !spiPin(miso, instance, PinMap_SPI_MISO, &cfg.miso, &cfg.misoAF) ||
        !spiPin(sck, instance, PinMap_SPI_SCLK, &cfg.sck, &cfg.sckAF)) {
        return false;
    }

    // As spiPinConfigure() fills an entry once all three pins are found
    spi->sck = cfg.sck;
    spi->sckAF = cfg.sckAF;
    spi->miso = cfg.miso;
    spi->misoAF = cfg.misoAF;
    spi->mosi = cfg.mosi;
    spi->mosiAF = cfg.mosiAF;
    spi->dev = (spiResource_t *)instance;
    spi->rcc = spiRcc(instance);
    spi->leadingEdge = false;

    return spiInit(device);
}
