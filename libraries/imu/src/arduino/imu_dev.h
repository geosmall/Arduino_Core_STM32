/*
 * imu_dev.h — the IMU class's C interface to Betaflight's gyro drivers
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * IMU.cpp sees only this header: the ported drivers' headers are C and stay
 * inside imu_dev.c. A device is a handle into a fixed pool (IMU_DEV_COUNT),
 * as Betaflight holds GYRO_COUNT gyros.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "stm32_def.h"
#include "PinNames.h"

#ifdef __cplusplus
extern "C" {
#endif

#define IMU_DEV_COUNT 2

typedef enum {
    IMU_DEV_ERR_ARG = -1,        // no SPI instance, a pin NC, or a clock not supported
    IMU_DEV_ERR_FULL = -2,       // every device in the pool is open
    IMU_DEV_ERR_BUS = -3,        // bfBusSpiInit() refused the instance or pins
    IMU_DEV_ERR_NOT_FOUND = -4,  // no supported gyro answered
    IMU_DEV_ERR_NO_ACC = -5,     // gyro found, but its accelerometer is not supported
    IMU_DEV_ERR_INIT = -6,       // the driver's set-up check failed (failureMode())
} imuDevError_e;

// Detect and initialise the gyro on cs, then apply preset (imuDevApplyPreset()).
// handle: a device this caller opened before, reopened in place, or -1 for a
// new one. maxClockHz caps the clock of every transfer after detection and
// the driver's set-up (0: no cap). Returns the handle, or an imuDevError_e.
int imuDevOpen(int handle, SPI_TypeDef *instance, PinName mosi, PinName miso,
               PinName sclk, PinName cs, uint32_t maxClockHz, uint8_t preset);

uint8_t imuDevWhoAmI(int handle);    // the BMI270's CHIP_ID
const char *imuDevName(int handle);

// preset: 0 SAFE, 1 SMOOTH, 2 BALANCED, 3 ACRO. Also sets both full-scale
// ranges to their widest (2000 dps, 16 g). Gives the output data rates set.
// BALANCED on an ICM-426xx resets the chip and runs Betaflight's set-up again,
// at the driver's own clock whatever maxClockHz is.
bool imuDevApplyPreset(int handle, uint8_t preset, uint16_t *gyroOdrHz, uint16_t *accOdrHz);

// The output data rates preset sets, without writing it
bool imuDevPresetRates(int handle, uint8_t preset, uint16_t *gyroOdrHz, uint16_t *accOdrHz);

// fsr: 0 250 dps / 2 g, 1 500 dps / 4 g, 2 1000 dps / 8 g, 3 2000 dps / 16 g
bool imuDevSetGyroFsr(int handle, uint8_t fsr);
bool imuDevSetAccFsr(int handle, uint8_t fsr);

void imuDevSetDataReadyInt(int handle, bool enable);

// Raw register access at the chip's register clock, on whichever ICM-426xx
// user bank is selected; a BMI270 read drops the chip's dummy byte
uint8_t imuDevReadReg(int handle, uint8_t reg);
void imuDevWriteReg(int handle, uint8_t reg, uint8_t value);

// Accel X, Y, Z then gyro X, Y, Z, raw, in the chip's axes
bool imuDevRead(int handle, int16_t accGyro[6]);

#ifdef __cplusplus
}
#endif
