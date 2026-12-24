/*
 * target.h — BF_Bus stand-in for a Betaflight target.h
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight builds one image per board, and its target.h names the SPI
 * buses and GPIO ports that board uses. BF_Bus is compiled once per MCU, so
 * every SPI instance the device header has is enabled, and the bus a sketch
 * uses is chosen at run time from BoardConfig (bfBusSpiInit()).
 */

#pragma once

#ifdef SPI1
#define USE_SPI_DEVICE_1
#endif
#ifdef SPI2
#define USE_SPI_DEVICE_2
#endif
#ifdef SPI3
#define USE_SPI_DEVICE_3
#endif
/* The F411's SPI4 and SPI5 are left out, as in Betaflight's F4 SPIDEV_COUNT (3);
 * the G4's SPI4, as Betaflight's G4 pin table has SPI1-3 only
 * (bus_spi_pinconfig.c:602-656).
 */
#if defined(SPI4) && SPIDEV_COUNT > 3 && !defined(STM32G4)
#define USE_SPI_DEVICE_4
#endif
/* H7: SPI5 is on DMA1/2 like SPI1-4. SPI6 is left out: its DMA is the BDMA, which
 * the core's DMA registry does not cover.
 */
#if defined(SPI5) && defined(STM32H7)
#define USE_SPI_DEVICE_5
#endif

/*
 * GPIO ports with an IO record (Betaflight's ioRecs[], 12 bytes per pin).
 * Ports A-E cover every SPI and chip-select pin of the boards this library
 * serves (the NERO, the WMO, the BetaFPV G473, the MATEK H743 and the HIL
 * rigs' targets). A pin on another
 * port has no record: IOGetByTag() returns NULL and bfBusSpiInit() refuses it.
 */
#define TARGET_IO_PORTA 0xffff
#define TARGET_IO_PORTB 0xffff
#define TARGET_IO_PORTC 0xffff
#define TARGET_IO_PORTD 0xffff
#define TARGET_IO_PORTE 0xffff

/*
 * SD card, for BF_SDCard (Betaflight common_pre.h:212 and a target's
 * USE_SDCARD_SPI). Only BF_SDCard's files test these; BF_Bus compiles the same
 * without them.
 */
#define USE_SDCARD
#define USE_SDCARD_SPI
// Betaflight's STM32 platform.h:339-341: asyncfatfs's cache in DMA_DATA memory
#define ENABLE_AFATFS_DMA_CACHE 1
