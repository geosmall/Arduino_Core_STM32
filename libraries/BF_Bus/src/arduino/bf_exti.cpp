/*
 * bf_exti.cpp — Betaflight's EXTI calls on this core's attachInterrupt()
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight's EXTI layer (src/platform/STM32/exti.c, commit f97bdbcf5)
 * defines the EXTI line interrupt handlers itself; so does the core
 * (cores/arduino/stm32/interrupt.cpp), so the two cannot both link. This glue
 * serves drivers/exti.h on the core's handlers instead:
 *
 * - EXTIConfig() sets the pin's GPIO configuration (its pull is kept by the
 *   core when the line is attached) and records the callback for its line;
 * - EXTIEnable() attaches the line with attachInterrupt(), EXTIDisable() and
 *   EXTIRelease() detach it;
 * - every line runs at the core's EXTI priority (EXTI_IRQ_PRIO, 6): the
 *   irqPriority argument is not applied. Betaflight's gyro priority is (0, 0),
 *   which this core's critical sections cannot mask; what a change here needs
 *   is in doc/INTERRUPT_PRIORITIES.md.
 *
 * As in Betaflight, one callback per EXTI line (pin number): a second pin on
 * the same line replaces the first. The callbacks are plain function
 * pointers, so the core's std::function holds them without allocating.
 */

#include <Arduino.h>

extern "C" {
#include "platform.h"

#include "drivers/exti.h"
#include "drivers/io.h"
#include "drivers/io_impl.h"
}

namespace {

constexpr int EXTI_LINE_COUNT = 16;

struct ExtiLine {
    extiCallbackRec_t *cb;
    IO_t io;
    uint32_t mode;
};

ExtiLine lines[EXTI_LINE_COUNT];

template <int LINE>
void lineHandler()
{
    extiCallbackRec_t *cb = lines[LINE].cb;
    if (cb && cb->fn) {
        cb->fn(cb);
    }
}

using Handler = void (*)(void);

constexpr Handler handlers[EXTI_LINE_COUNT] = {
    lineHandler<0>,  lineHandler<1>,  lineHandler<2>,  lineHandler<3>,
    lineHandler<4>,  lineHandler<5>,  lineHandler<6>,  lineHandler<7>,
    lineHandler<8>,  lineHandler<9>,  lineHandler<10>, lineHandler<11>,
    lineHandler<12>, lineHandler<13>, lineHandler<14>, lineHandler<15>,
};

PinName pinOf(IO_t io)
{
    return (PinName)((IO_GPIOPortIdx(io) << 4) | IO_GPIOPinIdx(io));
}

int lineOf(IO_t io)
{
    return IO_GPIOPinIdx(io);
}

} // namespace

extern "C" {

void EXTIInit(void)
{
}

void EXTIHandlerInit(extiCallbackRec_t *self, extiHandlerCallback *fn)
{
    self->fn = fn;
}

void EXTIConfig(IO_t io, extiCallbackRec_t *cb, int irqPriority, ioConfig_t config, extiTrigger_t trigger)
{
    (void)irqPriority;  // the core's EXTI_IRQ_PRIO applies

    if (!io) {
        return;
    }
    const int line = lineOf(io);
    if (lines[line].io && lines[line].io != io) {
        detachInterrupt((uint32_t)pinOf(lines[line].io));
    }

    IOConfigGPIO(io, config);

    lines[line].cb = cb;
    lines[line].io = io;
    switch (trigger) {
    case BETAFLIGHT_EXTI_TRIGGER_FALLING:
        lines[line].mode = FALLING;
        break;
    case BETAFLIGHT_EXTI_TRIGGER_BOTH:
        lines[line].mode = CHANGE;
        break;
    case BETAFLIGHT_EXTI_TRIGGER_RISING:
    default:
        lines[line].mode = RISING;
        break;
    }
}

void EXTIEnable(IO_t io)
{
    if (!io) {
        return;
    }
    const int line = lineOf(io);
    if (lines[line].io != io) {
        return;  // not configured by EXTIConfig()
    }
    attachInterrupt((uint32_t)pinOf(io), handlers[line], lines[line].mode);
}

void EXTIDisable(IO_t io)
{
    if (!io) {
        return;
    }
    detachInterrupt((uint32_t)pinOf(io));
}

void EXTIRelease(IO_t io)
{
    if (!io) {
        return;
    }
    const int line = lineOf(io);
    detachInterrupt((uint32_t)pinOf(io));
    if (lines[line].io == io) {
        lines[line] = ExtiLine{};
    }
}

} // extern "C"
