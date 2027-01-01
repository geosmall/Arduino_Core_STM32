/*
 * platform.h — BF_Bus stand-in for Betaflight's platform.h
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight's ported files include "platform.h" first. In Betaflight that
 * header pulls in the target, the MCU's device and LL headers, and the
 * platform traits (src/main/platform.h, src/platform/STM32/include/platform/
 * platform.h, commit f97bdbcf5). This file provides the subset the SPI bus
 * layer uses, on top of this core's device headers. Values copied from
 * Betaflight's platform.h are marked with their source; values that differ
 * are explained where they are defined.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "stm32_def.h"
#include "stm32yyxx_ll_bus.h"
#include "stm32yyxx_ll_dma.h"
#include "stm32yyxx_ll_gpio.h"
#include "stm32yyxx_ll_rcc.h"
#include "stm32yyxx_ll_spi.h"
// stm32f7xx_ll_ex.h uses the LL TIM calls (Betaflight platform.h includes it too)
#include "stm32yyxx_ll_tim.h"

#define NOINLINE __attribute__((noinline))

#if defined(STM32F7xx)
#ifndef STM32F7
#define STM32F7
#endif
#elif defined(STM32F4xx)
#ifndef STM32F4
#define STM32F4
#endif
#elif defined(STM32G4xx)
#ifndef STM32G4
#define STM32G4
#endif
#elif defined(STM32H7xx)
#ifndef STM32H7
#define STM32H7
#endif
#else
#error "BF_Bus: this MCU family is not ported yet"
#endif

#if defined(STM32F7) || defined(STM32F4)
/* Betaflight's F7 LL helpers for the DMA streams; the F4 has the same DMA
 * stream controller, and bus_spi_ll.c (used here on the F4 as well, in place
 * of Betaflight's Standard Peripheral Library driver) calls them on both.
 */
#include "platform/STM32/stm32f7xx_ll_ex.h"
#elif defined(STM32G4)
// Betaflight platform.h:40
#include "platform/STM32/stm32g4xx_ll_ex.h"
#elif defined(STM32H7)
// Betaflight platform.h:62, 69: the BDMA's LL calls, then the H7's LL helpers
#include "stm32yyxx_ll_bdma.h"
#include "platform/STM32/stm32h7xx_ll_ex.h"
#endif

/* Betaflight platform.h:47, 83, 158 (G4, H7, F7). On the F4 Betaflight has
 * one AF per bus (SPI_TRAIT_AF_PORT, :173) for its Standard Peripheral Library
 * driver; bus_spi_ll.c programs an AF per pin, which the F4 supports as well.
 */
#define SPI_TRAIT_AF_PIN 1

// Only the SPI bus type is compiled in: no I2C, no QSPI/OSPI.
#define USE_SPI
#define USE_DMA
#define USE_DMA_SPEC

// Betaflight platform.h:529, 701
#define USE_TIMER_AF
#define PLATFORM_TRAIT_RCC 1

/* Betaflight platform.h:532-566 (the F7's, G4's and H7's HAL encoding). Betaflight's F4
 * encoding (:561-576) uses Standard Peripheral Library constants, which this
 * core does not have; the F4 GPIO registers are the F7's, so the F4 uses the
 * F7 encoding and io_stm32.c's F7 GPIO setup.
 */
#define IO_CONFIG(mode, speed, pupd) ((mode) | ((speed) << 2) | ((pupd) << 5))

#define IOCFG_OUT_PP         IO_CONFIG(GPIO_MODE_OUTPUT_PP, GPIO_SPEED_FREQ_LOW,  GPIO_NOPULL)
#define IOCFG_OUT_PP_UP      IO_CONFIG(GPIO_MODE_OUTPUT_PP, GPIO_SPEED_FREQ_LOW,  GPIO_PULLUP)
#define IOCFG_OUT_PP_25      IO_CONFIG(GPIO_MODE_OUTPUT_PP, GPIO_SPEED_FREQ_HIGH, GPIO_NOPULL)
#define IOCFG_OUT_OD         IO_CONFIG(GPIO_MODE_OUTPUT_OD, GPIO_SPEED_FREQ_LOW,  GPIO_NOPULL)
#define IOCFG_AF_PP          IO_CONFIG(GPIO_MODE_AF_PP,     GPIO_SPEED_FREQ_LOW,  GPIO_NOPULL)
#define IOCFG_AF_PP_PD       IO_CONFIG(GPIO_MODE_AF_PP,     GPIO_SPEED_FREQ_LOW,  GPIO_PULLDOWN)
#define IOCFG_AF_PP_UP       IO_CONFIG(GPIO_MODE_AF_PP,     GPIO_SPEED_FREQ_LOW,  GPIO_PULLUP)
#define IOCFG_AF_OD          IO_CONFIG(GPIO_MODE_AF_OD,     GPIO_SPEED_FREQ_LOW,  GPIO_NOPULL)
#define IOCFG_IPD            IO_CONFIG(GPIO_MODE_INPUT,     GPIO_SPEED_FREQ_LOW,  GPIO_PULLDOWN)
#define IOCFG_IPU            IO_CONFIG(GPIO_MODE_INPUT,     GPIO_SPEED_FREQ_LOW,  GPIO_PULLUP)
#define IOCFG_IN_FLOATING    IO_CONFIG(GPIO_MODE_INPUT,     GPIO_SPEED_FREQ_LOW,  GPIO_NOPULL)
#define IOCFG_IPU_25         IO_CONFIG(GPIO_MODE_INPUT,     GPIO_SPEED_FREQ_HIGH, GPIO_PULLUP)

// Betaflight platform.h:582-585
#define IO_CONFIG_GET_MODE(cfg)  (((cfg) >> 0) & 0x03)
#define IO_CONFIG_GET_SPEED(cfg) (((cfg) >> 2) & 0x03)
#define IO_CONFIG_GET_OTYPE(cfg) (((cfg) >> 4) & 0x01)
#define IO_CONFIG_GET_PULL(cfg)  (((cfg) >> 5) & 0x03)

#if defined(STM32F7) || defined(STM32G4) || defined(STM32H7)
// Betaflight platform.h:607-613
#define SPI_IO_SPEED            GPIO_SPEED_FREQ_VERY_HIGH
#else
// Betaflight platform.h:601-606: GPIO_Speed_50MHz, the F4's high speed
#define SPI_IO_SPEED            GPIO_SPEED_FREQ_HIGH
#endif
/* bus_spi_ll.c takes the SCK pull from the clock polarity (_HIGH/_LOW, as on
 * the F7); Betaflight's F4 driver pulls SCK down in both modes (:603)
 */
#define SPI_IO_AF_CFG           IO_CONFIG(GPIO_MODE_AF_PP, SPI_IO_SPEED, GPIO_NOPULL)
#define SPI_IO_AF_SCK_CFG_HIGH  IO_CONFIG(GPIO_MODE_AF_PP, SPI_IO_SPEED, GPIO_PULLUP)
#define SPI_IO_AF_SCK_CFG_LOW   IO_CONFIG(GPIO_MODE_AF_PP, SPI_IO_SPEED, GPIO_PULLDOWN)
#define SPI_IO_AF_SDI_CFG       IO_CONFIG(GPIO_MODE_AF_PP, SPI_IO_SPEED, GPIO_PULLUP)
#define SPI_IO_CS_CFG           IO_CONFIG(GPIO_MODE_OUTPUT_PP, SPI_IO_SPEED, GPIO_NOPULL)
#define SPI_IO_CS_HIGH_CFG      IO_CONFIG(GPIO_MODE_INPUT, SPI_IO_SPEED, GPIO_PULLUP)

// Betaflight platform.h:618-654
#if defined(STM32F4)
#define SPIDEV_COUNT 3
#define MAX_SPI_PIN_SEL 2
#elif defined(STM32F7)
#define SPIDEV_COUNT 4
#define MAX_SPI_PIN_SEL 4
#elif defined(STM32G4)
#define SPIDEV_COUNT 4
#define MAX_SPI_PIN_SEL 2
#else // STM32H7
#define SPIDEV_COUNT 6
#define MAX_SPI_PIN_SEL 5
#endif

#if defined(STM32F4) || defined(STM32F7)
#define USE_TX_IRQ_HANDLER
#endif

#if defined(STM32H7)
#define CHECK_SPI_RX_DATA_AVAILABLE(instance) LL_SPI_IsActiveFlag_RXWNE(instance)
#define SPI_RX_DATA_REGISTER(base) ((base)->RXDR)
#else
#define CHECK_SPI_RX_DATA_AVAILABLE(instance) LL_SPI_IsActiveFlag_RXNE(instance)
#define SPI_RX_DATA_REGISTER(base) ((base)->DR)
#endif

#if defined(STM32F7)
/*
 * DMA buffers in DTCM, as Betaflight has them on the F7 (platform.h:460-464,
 * 828-831): DTCM is outside the D cache and reachable by DMA, so these need no
 * cache maintenance. The core's F7 linker scripts place .fastram_data and
 * .fastram_bss first in RAM, which starts in DTCM, and fail the link if they
 * do not fit there.
 */
#define USE_FAST_DATA
#define FAST_DATA_ZERO_INIT         __attribute__ ((section(".fastram_bss"), aligned(4)))
#define FAST_DATA                   __attribute__ ((section(".fastram_data"), aligned(4)))
#define DMA_DATA_ZERO_INIT          FAST_DATA_ZERO_INIT
#define DMA_DATA                    FAST_DATA
#define STATIC_DMA_DATA_AUTO        static DMA_DATA

#elif defined(STM32H7)

/*
 * DMA buffers in the dmaram sections, as Betaflight has them on the H7
 * (platform.h:466-469, 477-507). Betaflight links them into AXI SRAM and adds an
 * MPU region over them; this core's H7 linker scripts place them in D2 SRAM3,
 * which the core's MPU region keeps out of the D cache (hw_config.c), and fail
 * the link if they do not fit there. isDmaramUncached() answers from what the
 * MPU actually holds (memProtResolveDmaRam(), run by bfBusSpiInit()); until then
 * every buffer gets cache maintenance.
 */
#define USE_DMA_RAM
#define DMA_DATA_ZERO_INIT          __attribute__ ((section(".dmaram_bss"), aligned(32)))
#define DMA_DATA                    __attribute__ ((section(".dmaram_data"), aligned(32)))
#define STATIC_DMA_DATA_AUTO        static DMA_DATA

/* Betaflight platform.h:480: buffers in AXI SRAM, for SDMMC1's internal DMA, which
 * does not reach D2 SRAM. Cached, as in Betaflight: the user does the cache
 * maintenance. In .bss (zeroed) in this core's H7 linker scripts.
 */
#define DMA_RW_AXI                  __attribute__ ((section(".DMA_RW_AXI"), aligned(32)))

/* Betaflight's BDMA bounce buffers (bus_spi_ll.c) are for SPI6, which is not
 * enabled (arduino/target.h): they stay in ordinary RAM, unused.
 */
#define BDMA_RAM

extern uint8_t _dmaram_start__;
extern uint8_t _dmaram_end__;

// Betaflight platform.h:499-508
extern uint32_t dmaramUncachedBase;
extern uint32_t dmaramUncachedLength;

static inline bool isDmaramUncached(const void *addr, uint32_t len)
{
    const uint32_t offset = (uint32_t)addr - dmaramUncachedBase;

    // The second test cannot underflow: the first has established offset < length
    return (offset < dmaramUncachedLength) && (len <= dmaramUncachedLength - offset);
}

// Betaflight's DTCM data: the core's H7 linker scripts have no DTCM section
#define FAST_DATA_ZERO_INIT
#define FAST_DATA

// Betaflight STM32H7.mk:126 (-DMAX_MPU_REGIONS=16)
#define MAX_MPU_REGIONS 16

#else // STM32F4, STM32G4

/* Betaflight platform.h:454-459: no DMA_DATA section on the F4 or the G4. The
 * F4 has no cache; bus_spi_ll.c polls a buffer in CCM RAM at 0x10000000, which DMA cannot
 * reach, on both.
 */
#define DMA_DATA_ZERO_INIT
#define DMA_DATA
#define STATIC_DMA_DATA_AUTO        static

#endif // STM32F7 / STM32H7 / STM32F4, STM32G4

/*
 * Betaflight runs FAST_CODE from ITCM RAM on the F7 (platform.h:809-815,
 * .tcm_code in its linker script). This core has no ITCM section; the code
 * runs from flash through the ART accelerator and the I cache.
 */
#define FAST_CODE
#define FAST_CODE_NOINLINE          NOINLINE
#define FAST_IRQ_HANDLER

// Betaflight common_post.h:112-118: no flash in memory-mapped mode
#define MMFLASH_CODE
#define MMFLASH_CODE_NOINLINE

/*
 * NVIC priorities. Betaflight builds its priorities for priority group 2
 * (platform.h:856-860); this core runs priority group 4 (main.cpp premain:
 * four bits of preemption priority, no subpriority). The macros below encode
 * a priority as the 8-bit value the NVIC and BASEPRI hold under group 4, so
 * NVIC_PRIORITY_BASE() gives the preemption priority HAL_NVIC_SetPriority()
 * expects. drivers/nvic.h restates the priorities the bus uses.
 */
#define NVIC_PRIORITY_GROUPING NVIC_PRIORITYGROUP_4
#define NVIC_BUILD_PRIORITY(base, sub) ((((base) << 4) & 0xf0) | (0 * (sub)))
#define NVIC_PRIORITY_BASE(prio) (((prio) >> 4) & 0x0f)
#define NVIC_PRIORITY_SUB(prio) (0 * (prio))

#include "arduino/target.h"
