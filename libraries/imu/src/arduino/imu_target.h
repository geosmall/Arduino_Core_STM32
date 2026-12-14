/*
 * imu_target.h — the gyros this library carries
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * In Betaflight a target's header selects the gyro drivers built; here the
 * library carries one fixed set, included by each ported driver file after
 * "platform.h" (BF_Bus).
 */

#pragma once

#define USE_SPI_GYRO

#define USE_GYRO_SPI_MPU6000
#define USE_ACC_SPI_MPU6000

#define USE_GYRO_SPI_ICM20689       // ICM-20601/20602/20608/20689
#define USE_ACC_SPI_ICM20689

#define USE_GYRO_SPI_MPU9250
#define USE_ACC_SPI_MPU9250

#define USE_GYRO_SPI_ICM42605
#define USE_GYRO_SPI_ICM42688P
#define USE_ACCGYRO_IIM42653

#define USE_ACCGYRO_BMI270
