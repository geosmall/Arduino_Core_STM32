/*
 * This file is part of Cleanflight and Betaflight.
 *
 * Cleanflight and Betaflight are free software. You can redistribute
 * this software and/or modify this software under the terms of the
 * GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option)
 * any later version.
 *
 * Cleanflight and Betaflight are distributed in the hope that they
 * will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software.
 *
 * If not, see <http://www.gnu.org/licenses/>.
 */

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "platform.h"

// ARDUINO: common/printf.h dropped with dmaGetDisplayName()

#if defined(USE_DMA) && defined(STM32H7) // ARDUINO: every family's file is compiled here

#include "drivers/nvic.h"
#include "drivers/dma_impl.h"
#include "platform/dma.h"
#include "platform/rcc.h"
#include "drivers/resource.h"

/*
 * DMA descriptors.
 */
dmaChannelDescriptor_t dmaDescriptors[DMA_LAST_HANDLER] = {
    DEFINE_DMA_CHANNEL(DMA1, 0,  0),
    DEFINE_DMA_CHANNEL(DMA1, 1,  6),
    DEFINE_DMA_CHANNEL(DMA1, 2, 16),
    DEFINE_DMA_CHANNEL(DMA1, 3, 22),
    DEFINE_DMA_CHANNEL(DMA1, 4, 32),
    DEFINE_DMA_CHANNEL(DMA1, 5, 38),
    DEFINE_DMA_CHANNEL(DMA1, 6, 48),
    DEFINE_DMA_CHANNEL(DMA1, 7, 54),

    DEFINE_DMA_CHANNEL(DMA2, 0,  0),
    DEFINE_DMA_CHANNEL(DMA2, 1,  6),
    DEFINE_DMA_CHANNEL(DMA2, 2, 16),
    DEFINE_DMA_CHANNEL(DMA2, 3, 22),
    DEFINE_DMA_CHANNEL(DMA2, 4, 32),
    DEFINE_DMA_CHANNEL(DMA2, 5, 38),
    DEFINE_DMA_CHANNEL(DMA2, 6, 48),
    DEFINE_DMA_CHANNEL(DMA2, 7, 54),

    // BDMA channels 0-7 (D3 domain, for SPI6)
    // BDMA flags: 4 bits per channel (GIF, TCIF, HTIF, TEIF), flagsShift = channel * 4
    DEFINE_BDMA_CHANNEL(0,  0),
    DEFINE_BDMA_CHANNEL(1,  4),
    DEFINE_BDMA_CHANNEL(2,  8),
    DEFINE_BDMA_CHANNEL(3, 12),
    DEFINE_BDMA_CHANNEL(4, 16),
    DEFINE_BDMA_CHANNEL(5, 20),
    DEFINE_BDMA_CHANNEL(6, 24),
    DEFINE_BDMA_CHANNEL(7, 28),
};

/* ARDUINO: Betaflight's DMA IRQ handlers, dmaEnable() and dmaSetHandler() are not
 * compiled here. The core's cores/arduino/stm32/dma.c defines every DMA stream
 * handler; arduino/bf_dma.c enables the clock and routes a stream's interrupt
 * to its descriptor's callback through the core's dispatch.
 */

int dmaGetHandlerCount(void)
{
    return DMA_LAST_HANDLER;
}

// ARDUINO: dmaGetDisplayName() dropped: it serves Betaflight's CLI only

uint32_t dmaGetDataLength(dmaResource_t *ref)
{
#if defined(STM32H7A3xx) || defined(STM32H7A3xxQ)
    if ((uint32_t)ref >= CD_AHB2PERIPH_BASE) {
#else
    if ((uint32_t)ref >= D3_AHB1PERIPH_BASE) {
#endif
        return LL_EX_BDMA_GetDataLength((BDMA_Channel_TypeDef *)ref);
    }
    return LL_EX_DMA_GetDataLength((DMA_ARCH_TYPE *)ref);
}

#endif
