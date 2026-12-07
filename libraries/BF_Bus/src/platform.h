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
#include "platform/STM32/stm32f7xx_ll_ex.h"
// Betaflight platform.h:157-158
#define SPI_TRAIT_AF_PIN 1
#else
#error "BF_Bus: this MCU family is not ported yet"
#endif

// Only the SPI bus type is compiled in: no I2C, no QSPI/OSPI.
#define USE_SPI
#define USE_DMA
#define USE_DMA_SPEC

// Betaflight platform.h:529, 701
#define USE_TIMER_AF
#define PLATFORM_TRAIT_RCC 1

#if defined(STM32F7)

// Betaflight platform.h:532-566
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

// Betaflight platform.h:607-613
#define SPI_IO_AF_CFG           IO_CONFIG(GPIO_MODE_AF_PP, GPIO_SPEED_FREQ_VERY_HIGH, GPIO_NOPULL)
#define SPI_IO_AF_SCK_CFG_HIGH  IO_CONFIG(GPIO_MODE_AF_PP, GPIO_SPEED_FREQ_VERY_HIGH, GPIO_PULLUP)
#define SPI_IO_AF_SCK_CFG_LOW   IO_CONFIG(GPIO_MODE_AF_PP, GPIO_SPEED_FREQ_VERY_HIGH, GPIO_PULLDOWN)
#define SPI_IO_AF_SDI_CFG       IO_CONFIG(GPIO_MODE_AF_PP, GPIO_SPEED_FREQ_VERY_HIGH, GPIO_PULLUP)
#define SPI_IO_CS_CFG           IO_CONFIG(GPIO_MODE_OUTPUT_PP, GPIO_SPEED_FREQ_VERY_HIGH, GPIO_NOPULL)
#define SPI_IO_CS_HIGH_CFG      IO_CONFIG(GPIO_MODE_INPUT, GPIO_SPEED_FREQ_VERY_HIGH, GPIO_PULLUP)

// Betaflight platform.h:618-640, 652-654
#define SPIDEV_COUNT 4
#define MAX_SPI_PIN_SEL 4
#define USE_TX_IRQ_HANDLER

#define CHECK_SPI_RX_DATA_AVAILABLE(instance) LL_SPI_IsActiveFlag_RXNE(instance)
#define SPI_RX_DATA_REGISTER(base) ((base)->DR)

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

#endif // STM32F7

/*
 * Betaflight runs FAST_CODE from ITCM RAM on the F7 (platform.h:809-815,
 * .tcm_code in its linker script). This core has no ITCM section; the code
 * runs from flash through the ART accelerator and the I cache.
 */
#define FAST_CODE
#define FAST_CODE_NOINLINE          NOINLINE
#define FAST_IRQ_HANDLER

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
