/*
 * blackbox_io_impl.h — the functions a blackbox device provides
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight switches on blackboxConfig()->device in every function of
 * blackbox_io.c, which links every device. Here each device fills this table, as
 * Betaflight's flash chips fill flashVTable_t, and a sketch links the one it names.
 */

#pragma once

#include "blackbox_io.h"

struct blackboxDeviceVTable_s {
    void (*poll)(void);
    bool (*write)(const uint8_t *data, uint32_t length);
    void (*flush)(void);
    bool (*flushForce)(void);
    bool (*flushForceComplete)(void);
    bool (*open)(void);
    bool (*beginLog)(void);
    bool (*endLog)(bool retainLog);
    bool (*isFull)(void);
    bool (*isWorking)(void);
    int32_t (*getLogNumber)(void);
    // Both NULL on a device that is not erased
    bool (*eraseAll)(void);
    bool (*isErased)(void);
};
