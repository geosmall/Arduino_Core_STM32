/*
 * blackbox_io.c — the blackbox calls, passed to the device in use
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The interface of Betaflight's blackbox_io.c (commit f97bdbcf5); its device cases are
 * in blackbox_sdcard.c and blackbox_flash.c.
 */

#include <stddef.h>

#include "blackbox_io_impl.h"

static const blackboxDeviceVTable_t *blackboxDevice;

void blackboxDeviceSelect(const blackboxDeviceVTable_t *device)
{
    blackboxDevice = device;
}

void blackboxDevicePoll(void)
{
    if (blackboxDevice) {
        blackboxDevice->poll();
    }
}

bool blackboxDeviceWrite(const uint8_t *data, uint32_t length)
{
    return blackboxDevice && blackboxDevice->write(data, length);
}

void blackboxDeviceFlush(void)
{
    if (blackboxDevice) {
        blackboxDevice->flush();
    }
}

bool blackboxDeviceFlushForce(void)
{
    return blackboxDevice && blackboxDevice->flushForce();
}

bool blackboxDeviceFlushForceComplete(void)
{
    return blackboxDevice && blackboxDevice->flushForceComplete();
}

bool blackboxDeviceOpen(void)
{
    return blackboxDevice && blackboxDevice->open();
}

bool blackboxDeviceBeginLog(void)
{
    return blackboxDevice && blackboxDevice->beginLog();
}

bool blackboxDeviceEndLog(bool retainLog)
{
    return blackboxDevice && blackboxDevice->endLog(retainLog);
}

bool isBlackboxDeviceFull(void)
{
    return blackboxDevice && blackboxDevice->isFull();
}

bool isBlackboxDeviceWorking(void)
{
    return blackboxDevice && blackboxDevice->isWorking();
}

int32_t blackboxGetLogNumber(void)
{
    return blackboxDevice ? blackboxDevice->getLogNumber() : -1;
}

bool blackboxEraseAll(void)
{
    return blackboxDevice && blackboxDevice->eraseAll && blackboxDevice->eraseAll();
}

bool isBlackboxErased(void)
{
    return !blackboxDevice || !blackboxDevice->isErased || blackboxDevice->isErased();
}
