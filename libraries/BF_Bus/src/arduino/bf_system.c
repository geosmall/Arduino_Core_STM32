/*
 * bf_system.c — Betaflight's system and time calls on this core
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The calls of drivers/system.h and drivers/time.h that ported files make and
 * the core does not provide. delay() and millis() are the core's (same
 * signatures). Betaflight's own versions are in
 * src/platform/common/stm32/system.c (commit f97bdbcf5).
 */

#include "platform.h"

#include "drivers/system.h"
#include "drivers/time.h"

#include "dwt.h"

// Betaflight system.c:173-176
uint32_t getCycleCounter(void)
{
    return DWT->CYCCNT;
}

// Betaflight system.c:200-203, usTicks being SystemCoreClock / 1000000
uint32_t clockMicrosToCycles(uint32_t micros)
{
    return micros * (SystemCoreClock / 1000000);
}

/* The core's delayMicroseconds() is static inline in wiring_time.h, so ported
 * C files, which do not include it, have nothing to link against. This is the
 * core's DWT loop, as every sketch's delayMicroseconds() runs it.
 */
void delayMicroseconds(timeUs_t us)
{
    dwt_ensureRunning();
    const int32_t start = (int32_t)dwt_getCycles();
    const int32_t cycles = (int32_t)(us * (SystemCoreClock / 1000000));

    do {
        dwt_ensureRunning();
    } while ((int32_t)dwt_getCycles() - start < cycles);
}

/* Betaflight's micros() for interrupt and masked contexts. The core's micros() reads
 * SysTick, whose interrupt at priority 0 no BASEPRI masks here. Its one caller
 * (flash.c flashIsReadyOrFail()) runs in neither.
 */
timeUs_t microsISR(void)
{
    return micros();
}

/* Betaflight's failureMode() flashes the LEDs and resets: its drivers call it
 * when a device fails its set-up check (a gyro reading all 0xFF). Here the
 * mode is recorded for the library that called the driver to report
 * (bfFailureModeTake()); the caller decides what failure means.
 */
static volatile int lastFailureMode = -1;

void failureMode(failureMode_e mode)
{
    lastFailureMode = (int)mode;
}

int bfFailureModeTake(void)
{
    const int mode = lastFailureMode;
    lastFailureMode = -1;
    return mode;
}
