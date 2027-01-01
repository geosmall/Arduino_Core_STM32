/*
 * BF_Flash.h — Betaflight's SPI NOR flash driver and flashfs for this core
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight's flash device layer (drivers/flash/flash.c), M25P16 family driver
 * (flash_m25p16.c, its chip table included) and flashfs (io/flashfs.c), from
 * Betaflight commit f97bdbcf5, on BF_Bus. The Betaflight API is used as it is:
 * flashfsWrite(), flashfsFlushAsync(), flashfsReadAbs(), flashfsEraseCompletely()
 * then flashfsEraseAsync() until flashfsIsReady(), ...
 *
 * Order, as in Betaflight's init: bfBusSpiInit() for the chip's bus, then
 * bfFlashSpiInit(), then any other device on any bus, then spiInitBusDMA() once.
 *
 * In flight, only flashfsWrite(data, len, false) and flashfsFlushAsync(): they never
 * wait for the chip. Check flashfsGetWriteBufferFreeSpace() first: a write longer than
 * the free space overwrites what is queued (BF_Blackbox's calls do this). flashfsWrite(..., true), flashfsFlushSync(),
 * flashfsSeekAbs(), flashfsReadAbs(), the erase calls and flashfsInit() wait for the
 * chip: on the ground only. Each wait has a time limit (flash_m25p16.c); past it the call
 * gives up, a read returns 0 bytes and flashHasFailed() is true until the chip is ready
 * again.
 */

#pragma once

#include <BF_Bus.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "drivers/flash/flash.h"
#include "io/flashfs.h"

/* Start the flash chip on an SPI bus already set up with bfBusSpiInit(), then flashfs
 * over the whole chip, writing after the last log on it. Once per start; blocks about
 * 50 ms. maxClockHz caps the SPI clock below the chip's limits, for a chip on a
 * jumper-wired breakout (a HIL rig); a board with the chip on its own PCB passes 0.
 * False if the bus is not set up, the pin has no IO record, no chip in the table answers,
 * or the chip stays busy for 5 s (an erase cut by a restart) (flashfsIsSupported() is then false too): make no other call here then,
 * there is no driver behind them.
 */
bool bfFlashSpiInit(SPI_TypeDef *instance, PinName cs, uint32_t maxClockHz);

#ifdef __cplusplus
}

#include <Print.h>

/* Send [start, start + len) of the chip to `out` as text lines with checks, for
 * ci/flashlog_fetch.py --range; the format is FlashLog's (its header, DUMP):
 *   B <start> <len>                    hex
 *   D <address> <data> <CRC-16>        up to 32 bytes a line, CRC-16/CCITT-FALSE
 *   E <len> <CRC-32>                   over all the data, IEEE
 *   X <address>                        in place of the rest: the chip did not answer
 * The logs lie from 0 to flashfsGetOffset(), each from a 2 KiB boundary, found by their
 * headers. On the ground, with no log open. False, and nothing sent, for a range outside
 * the chip, no chip or an erase under way; false after an X line, or when `out` takes
 * nothing for BF_FLASH_DUMP_STALL_MS.
 */
#define BF_FLASH_DUMP_STALL_MS 50
bool bfFlashDump(Print &out, uint32_t start, uint32_t len);

namespace BoardConfig { struct StorageConfig; }

/* Start the flash chip from a board's StorageConfig (BF_FLASH): its SPI bus, then
 * bfFlashSpiInit() at the chip's clock; freq_hz is not used. The caller still runs
 * spiInitBusDMA() after the last device on any bus. False for any other backend and
 * where those calls refuse.
 */
bool bfFlashInit(const BoardConfig::StorageConfig &config);
#endif
