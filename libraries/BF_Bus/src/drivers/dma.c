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

#ifdef USE_DMA

#include "drivers/dma_impl.h"

// ARDUINO: streams are claimed in the core's DMA registry, shared with its other users
#include "platform/dma.h"
#include "stm32/dma.h"
#include "arduino/bf_dma.h"

bool dmaAllocate(dmaIdentifier_e identifier, resourceOwner_e owner, uint8_t resourceIndex)
{
    const int index = DMA_IDENTIFIER_TO_INDEX(identifier);
    const int handlerCount = dmaGetHandlerCount();
    // Prevent Wstringop-overflow warning
    if (index < 0 || index >= handlerCount) {
        return false;
    }

    if (dmaDescriptors[index].resourceOwner.owner != OWNER_FREE) {
        return false;
    }

#ifdef STM32H7
    // ARDUINO: the core's registry covers DMA1 and DMA2 only, not the H7's BDMA,
    // whose one SPI user (SPI6) is not enabled (arduino/target.h)
    if (IS_BDMA_DESCRIPTOR(&dmaDescriptors[index])) {
        return false;
    }
#endif

    // ARDUINO: the stream must also be free in the core's registry, where DShot,
    // UART and the other core drivers claim theirs
    if (dma_claim((DMA_TypeDef *)dmaDescriptors[index].dma, bfDmaCoreStream(identifier)) != 0) {
        return false;
    }

    dmaDescriptors[index].resourceOwner.owner = owner;
    dmaDescriptors[index].resourceOwner.index = resourceIndex;

    return true;
}

const resourceOwner_t *dmaGetOwner(dmaIdentifier_e identifier)
{
    const int index = DMA_IDENTIFIER_TO_INDEX(identifier);
    const int handlerCount = dmaGetHandlerCount();
    if (index < 0 || index >= handlerCount) {
        return &resourceOwnerInvalid;
    }
    return &dmaDescriptors[index].resourceOwner;
}

dmaIdentifier_e dmaGetIdentifier(const dmaResource_t* channel)
{
    const int handlerCount = dmaGetHandlerCount();
    for (int i = 0; i < handlerCount; i++) {
        if (dmaDescriptors[i].ref == channel) {
            return i + 1;
        }
    }

    return 0;
}

dmaChannelDescriptor_t* dmaGetDescriptorByIdentifier(const dmaIdentifier_e identifier)
{
    return &dmaDescriptors[DMA_IDENTIFIER_TO_INDEX(identifier)];
}

uint32_t dmaGetChannel(const uint8_t channel)
{
    return ((uint32_t)channel*2)<<24;
}
#endif
