/*
 * bf_dma.h — Betaflight DMA descriptors in this core's DMA registry
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#pragma once

#include "drivers/dma.h"

/* The stream (F4, F7, H7) or channel (G4, from 0) of a descriptor in the core's
 * DMA registry (cores/arduino/stm32/dma.c), which numbers each controller's
 * streams or channels from 0. Taken from the identifier, not
 * descriptor->stream: Betaflight's G4 descriptors carry no stream until
 * spiInitBusDMA() sets one, after dmaAllocate().
 */
static inline uint32_t bfDmaCoreStream(dmaIdentifier_e identifier)
{
    return DMA_IDENTIFIER_TO_INDEX(identifier) % 8;
}
