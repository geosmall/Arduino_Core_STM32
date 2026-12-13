/*
 * imu_gyro.h — the gyro configuration the ported drivers read
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight keeps these in parameter groups (pg/gyrodev.h, sensors/gyro.h,
 * commit f97bdbcf5), which are not ported. gyroDeviceConfig_t is Betaflight's
 * struct as is, filled by the glue (imu_dev.c) for each device; gyroConfig_t
 * carries the one field the drivers read, at Betaflight's default.
 */

#pragma once

#include <stdint.h>

#include "common/sensor_alignment.h"
#include "drivers/io_types.h"

// Betaflight pg/gyrodev.h
typedef struct gyroDeviceConfig_s {
    int8_t index;
    uint8_t busType;
    uint8_t spiBus;
    ioTag_t csnTag;
    uint8_t i2cBus;
    uint8_t i2cAddress;
    ioTag_t extiTag;
    uint8_t alignment;        // sensor_align_e
    sensorAlignment_t customAlignment;
    ioTag_t clkIn;
} gyroDeviceConfig_t;

// Betaflight sensors/gyro.h gyroConfig_t, the field the drivers read
typedef struct gyroConfig_s {
    uint8_t gyro_hardware_lpf;  // gyroHardwareLpf_e; Betaflight's default GYRO_HARDWARE_LPF_NORMAL
} gyroConfig_t;

const gyroConfig_t *gyroConfig(void);
