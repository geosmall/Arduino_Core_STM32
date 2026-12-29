/*
 * BF_SDCard.h — Betaflight's SD card driver and asyncfatfs for this core
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight's SD card driver (drivers/sdcard.c, sdcard_spi.c,
 * sdcard_standard.c; on the H7's SDMMC1 sdcard_sdio_baremetal.c and
 * platform/STM32/sdio_h7xx.c) and asyncfatfs (io/asyncfatfs/asyncfatfs.c,
 * fat_standard.c), from Betaflight commit f97bdbcf5, on BF_Bus. The Betaflight
 * API is used as it is: afatfs_poll() from a background task, as Betaflight's
 * TASK_MAIN does, then afatfs_getFilesystemState(), afatfs_fopen(),
 * afatfs_fwrite(), afatfs_fclose(), ...
 *
 * SPI card: order, as in Betaflight's init (fc/init.c: sdCardAndFSInit() at :854, then
 * spiInitBusDMA() at :1048/:1059): bfBusSpiInit() for the card's bus, then
 * bfSdCardSpiInit(), which registers the card on the bus and runs sdcard_init()
 * and afatfs_init(), then any other device on its bus, then spiInitBusDMA()
 * once. spiInitBusDMA() enables DMA only on a bus with a device registered
 * (bus_spi.c spiSetBusInstance()), so called earlier it leaves the card's bus
 * polled. sdcard_init() blocks about 1 s (the card's power-up wait); the card
 * and filesystem are then brought up by afatfs_poll(), which never waits that
 * long.
 *
 * SDMMC card: bfSdCardSdioInit() alone; no bus set-up.
 *
 * From a board's target header: bfSdCardInit(BoardConfig::storage) for either.
 * Blackbox logs: Betaflight's device layer, blackbox/blackbox_io.h.
 */

#pragma once

#include <BF_Bus.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "drivers/sdcard.h"
#include "io/asyncfatfs/asyncfatfs.h"
#include "blackbox/blackbox_io.h"
#include "drivers/usb_msc.h"

/* Start the SD card on an SPI bus already set up with bfBusSpiInit(), with its
 * chip select pin and an optional card detect pin (NC: the card is taken as
 * present, as in Betaflight). maxClockHz caps the operational SPI clock below
 * Betaflight's 25 MHz, for a card on a jumper-wired breakout only (a HIL rig);
 * every board with the card on its own PCB passes 0 and runs Betaflight's
 * clock. Not BoardConfig's freq_hz: the flight targets' values are for the
 * previous SD driver. False if the bus is not set up or a pin has no IO record.
 */
bool bfSdCardSpiInit(SPI_TypeDef *instance, PinName cs, PinName detect, bool detectInverted,
                     uint32_t maxClockHz);

#ifdef USE_SDCARD_SDIO
/* Start the SD card on SDMMC1 (H7 variants with HAL_SD_MODULE_ENABLED): 4-bit,
 * CK PC12, CMD PD2, D0-D3 PC8-PC11, an optional card detect pin (NC: the card is
 * taken as present). The HAL sets the clock from the card: at most 50 MHz with
 * a 100 MHz SDMMC kernel clock. Blocks while the HAL initialises the card.
 * False if the detect pin has no IO record; a card that does not start shows
 * in sdcard_isFunctional().
 */
bool bfSdCardSdioInit(PinName detect, bool detectInverted);
#endif

#ifdef __cplusplus
}

namespace BoardConfig { struct StorageConfig; }

/* Start the SD card from a board's StorageConfig: BF_SDCARD sets up the SPI bus
 * and the card (bfBusSpiInit(), bfSdCardSpiInit() at Betaflight's clock; the
 * caller still runs spiInitBusDMA() after the last device on any bus),
 * BF_SDCARD_SDMMC the card on SDMMC1. The card detect pin comes from the config.
 * False for any other backend and where those calls refuse.
 */
bool bfSdCardInit(const BoardConfig::StorageConfig &config);

#ifdef USE_USB_MSC
/* USB mass-storage mode: the board's SD card as a USB drive, in place of the serial
 * port. systemResetToMsc() asks for it and restarts; then, first in setup():
 *   if (mscCheckBootAndReset() && bfMscStart(BoardConfig::storage)) {
 *     for (;;) mscTask();
 *   }
 * It starts the card, then the USB. The PC alone uses the card from here on: no
 * asyncfatfs. mscTask() restarts the board out of the mode once the PC ejects the
 * drive; any other reset or a power cycle leaves it too. The PC's requests are served
 * in the USB interrupt, for as long as the card takes: nothing flies in this mode.
 * False if no card starts; the serial port then runs as usual.
 */
bool bfMscStart(const BoardConfig::StorageConfig &config);
#endif
#endif
