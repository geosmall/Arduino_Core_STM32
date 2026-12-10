/*
 * bf_dma.c — Betaflight's DMA enable and handler registration on this core
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight defines the DMA stream IRQ handlers itself and dispatches each to
 * its descriptor's callback (src/platform/STM32/dma_stm32f7xx.c,
 * dma_stm32g4xx.c, dma_stm32h7xx.c, commit f97bdbcf5). This core already defines every DMA stream handler and
 * dispatches through its own registry (cores/arduino/stm32/dma.c), shared by
 * the core's drivers, so Betaflight's handlers are not compiled. Here
 * dmaSetHandler() registers a trampoline with the core's dispatch that calls
 * the descriptor's callback with the descriptor, as Betaflight's handler does.
 * dmaAllocate() (drivers/dma.c) claims the stream in the core's registry.
 */

#include "platform.h"

#include "drivers/dma_impl.h"
#include "platform/dma.h"
#include "platform/rcc.h"

#include "stm32/dma.h"

#include "arduino/bf_dma.h"

// Betaflight dma_stm32f7xx.c:81-84, dma_stm32g4xx.c:80-85, dma_stm32h7xx.c:103-116
static void enableDmaClock(int index)
{
#if defined(STM32H7)
    /* No BDMA clock: the core's registry has no BDMA channels, so dmaAllocate()
     * refuses them (drivers/dma.c) and no descriptor here is a BDMA one.
     */
#endif
    RCC_ClockCmd(dmaDescriptors[index].dma == DMA1 ? RCC_AHB1(DMA1) : RCC_AHB1(DMA2), ENABLE);
#if defined(STM32G4)
    // G4 has an independent enable bit for DMAMUX
    RCC_ClockCmd(RCC_AHB1(DMAMUX1), ENABLE);
#endif
}

static void dmaIrqTrampoline(void *context)
{
    dmaChannelDescriptor_t *descriptor = (dmaChannelDescriptor_t *)context;
    dmaCallbackHandlerFuncPtr handler = descriptor->irqHandlerCallback;

    if (handler) {
        handler(descriptor);
    }
}

void dmaEnable(dmaIdentifier_e identifier)
{
    const int index = DMA_IDENTIFIER_TO_INDEX(identifier);

    enableDmaClock(index);
}

void dmaSetHandler(dmaIdentifier_e identifier, dmaCallbackHandlerFuncPtr callback, uint32_t priority, uint32_t userParam)
{
    const int index = DMA_IDENTIFIER_TO_INDEX(identifier);
    dmaChannelDescriptor_t *descriptor = &dmaDescriptors[index];
    DMA_TypeDef *dma = (DMA_TypeDef *)descriptor->dma;

    enableDmaClock(index);
    descriptor->irqHandlerCallback = callback;
    descriptor->userParam = userParam;

    /* dmaAllocate() claimed the stream in the core's registry, which takes a
     * callback only on a free stream: release our own claim and register the
     * trampoline in its place. Never release a stream this library does not own.
     */
    if (descriptor->resourceOwner.owner == OWNER_FREE) {
        return;
    }
    const uint32_t stream = bfDmaCoreStream(identifier);
    dma_release(dma, stream);
    if (dma_set_handler(dma, stream, dmaIrqTrampoline, descriptor) != 0) {
        return;
    }

    HAL_NVIC_SetPriority((IRQn_Type)descriptor->irqN, NVIC_PRIORITY_BASE(priority), NVIC_PRIORITY_SUB(priority));
    HAL_NVIC_EnableIRQ((IRQn_Type)descriptor->irqN);
}
