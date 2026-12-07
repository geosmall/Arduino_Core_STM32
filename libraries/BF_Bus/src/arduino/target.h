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
// The F411's SPI4 and SPI5 are left out, as in Betaflight's F4 SPIDEV_COUNT (3)
#if defined(SPI4) && SPIDEV_COUNT > 3
#define USE_SPI_DEVICE_4
#endif

/*
 * GPIO ports with an IO record (Betaflight's ioRecs[], 12 bytes per pin).
 * Ports A-E cover every pin of the boards this library serves (the NERO and
 * the WMO are 64-pin parts, the MATEK H743 a 100-pin part). A pin on another
 * port has no record: IOGetByTag() returns NULL and bfBusSpiInit() refuses it.
 */
#define TARGET_IO_PORTA 0xffff
#define TARGET_IO_PORTB 0xffff
#define TARGET_IO_PORTC 0xffff
#define TARGET_IO_PORTD 0xffff
#define TARGET_IO_PORTE 0xffff
