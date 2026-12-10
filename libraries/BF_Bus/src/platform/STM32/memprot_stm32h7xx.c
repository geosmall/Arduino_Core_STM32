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

#include "platform.h"

#include "drivers/memprot.h"

#if defined(STM32H7) // ARDUINO: every family's files are compiled here

// Defined in linker script
extern uint8_t dmaram_start;
extern uint8_t dmaram_end;

extern uint8_t dmarwaxi_start;
extern uint8_t dmarwaxi_end;

extern uint8_t bdmaram_start;
extern uint8_t bdmaram_end;

/* ARDUINO: Betaflight's region table (mpuRegions[], mpuRegionCount) dropped: the
 * core programs the MPU (cores/arduino/stm32/hw_config.c: D2 SRAM3, where the
 * core's H7 linker scripts place the dmaram sections, non-cacheable). The
 * read-back below judges what that leaves uncached.
 */

/* The part of the dmaram sections that is genuinely uncached.
 *
 * bus_spi skips the cache maintenance around a DMA transfer when the buffer is in memory
 * the processor is keeping out of the D cache. Which memory that is cannot be read off
 * the region table: rounding each region up to a power-of-two window makes overlaps
 * routine, and in an overlap the highest-numbered region's attributes win over all of it,
 * so a neighbouring region can strip the shareable bit off dmaram without either section
 * moving.
 *
 * Reading it back from the programmed MPU settles it, and costs nothing in the hot path
 * beyond two loads. A configuration that does not deliver an uncached dmaram narrows the
 * range, or empties it, and the transfers that fall outside get the maintenance they need
 * - slower, rather than wrong.
 *
 * Zero until resolved, which reads as "cached" for every address.
 */
FAST_DATA_ZERO_INIT uint32_t dmaramUncachedBase;
FAST_DATA_ZERO_INIT uint32_t dmaramUncachedLength;

void memProtResolveDmaRam(void)
{
#ifdef USE_DMA_RAM
    uint32_t uncachedStart;
    uint32_t uncachedEnd;

    memProtFindUncachedRange((uint32_t)&dmaram_start, (uint32_t)&dmaram_end, &uncachedStart, &uncachedEnd);

    dmaramUncachedBase = uncachedStart;
    dmaramUncachedLength = uncachedEnd - uncachedStart;
#endif
}

#endif // STM32H7
