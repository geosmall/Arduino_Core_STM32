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
 * USE_SDCARD_SPI, USE_SDCARD_SDIO). Only BF_SDCard's files test these; BF_Bus compiles the same
 * without them.
 */
#define USE_SDCARD
#define USE_SDCARD_SPI
// Betaflight's STM32 platform.h:339-341: asyncfatfs's cache in DMA_DATA memory
#define ENABLE_AFATFS_DMA_CACHE 1

/*
 * SPI flash, for BF_Flash (Betaflight common_pre.h and common_post.h: USE_FLASH_CHIP,
 * USE_FLASHFS, USE_FLASH_SPI, USE_FLASH_M25P16). Only BF_Flash's files test these.
 */
#define USE_FLASH_CHIP
#define USE_FLASH_SPI
#define USE_FLASH_M25P16
#define USE_FLASHFS

/* The H7's SDMMC driver runs on HAL's SD module, which a variant switches on.
 * Betaflight target/STM32H743/target.h: ENABLE_SDIO_INIT, ENABLE_SDIO_PIN_CONFIG.
 */
#if defined(STM32H7) && defined(HAL_SD_MODULE_ENABLED)
#define USE_SDCARD_SDIO
#define ENABLE_SDIO_INIT 1
#define ENABLE_SDIO_PIN_CONFIG 1
/* asyncfatfs's sector cache, 11 by default: 32 (16 KB) hold about 250 ms of a 63 KB/s
 * log. Some cards take about 50 ms for each of some 30 write commands in a row, and at
 * every 4 MB of a log asyncfatfs writes several directory and FAT blocks one by one.
 * Betaflight sets 32 on its RP2350 targets, 128 on X32M7B.
 */
#define AFATFS_NUM_CACHE_SECTORS 32
#endif

/* asyncfatfs's sector cache. On the H7 not DMA_DATA, which is in D2 SRAM here:
 * SDMMC1's own DMA reaches AXI SRAM only. An H7 SPI card's DMA reaches both, with
 * the bus layer's cache maintenance.
 */
#if defined(STM32H7)
#define AFATFS_CACHE_MEMORY DMA_RW_AXI
#else
#define AFATFS_CACHE_MEMORY DMA_DATA_ZERO_INIT
#endif
