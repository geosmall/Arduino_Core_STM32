/*
 * imu_dev.c — Betaflight's gyro drivers behind the IMU class
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Detection and set-up are Betaflight's (commit f97bdbcf5), in the order of
 * its init: gyroPreInit(), then gyroInit() (sensors/gyro_init.c: mpuDetect(),
 * gyroDetect(), gyroInitSensor()), then accInit() (sensors/acceleration_init.c),
 * then the gyro task's first readFn() call, which with no data-ready
 * interrupt (mpuIntExtiTag IO_TAG_NONE) sets polled reads. Transfers are
 * polled: SPI DMA is off for the IMU.
 *
 * After Betaflight's set-up this glue applies the IMU library's preset and
 * full-scale ranges (imuDevApplyPreset(), imuDevSet*Fsr()). BALANCED on the
 * ICM-426xx is Betaflight's set-up itself, at INav's 4 kHz; the other presets
 * overwrite the rates and filters it wrote.
 */

#include <string.h>

#include "platform.h"
#include "arduino/imu_target.h"

#include "BF_Bus.h"

#include "drivers/bus.h"
#include "drivers/bus_spi.h"
#include "drivers/io.h"
#include "drivers/system.h"
#include "drivers/time.h"

#include "drivers/accgyro/accgyro.h"
#include "drivers/accgyro/accgyro_mpu.h"
#include "drivers/accgyro/accgyro_spi_bmi270.h"
#include "drivers/accgyro/accgyro_spi_icm20689.h"
#include "drivers/accgyro/accgyro_spi_icm426xx.h"
#include "drivers/accgyro/accgyro_spi_mpu6000.h"
#include "drivers/accgyro/accgyro_spi_mpu9250.h"
#include "drivers/accgyro/gyro_sync.h"

#include "arduino/imu_dev.h"
#include "arduino/imu_gyro.h"

// Betaflight's gyroConfig() default (sensors/gyro.c pgResetFn_gyroConfig)
static const gyroConfig_t imuGyroConfig = {
    .gyro_hardware_lpf = GYRO_HARDWARE_LPF_NORMAL,
};

const gyroConfig_t *gyroConfig(void)
{
    return &imuGyroConfig;
}

// Betaflight sensors/gyro_init.c GYRO_BUF_SIZE
#define IMU_BUF_SIZE 32

typedef struct imuDev_s {
    bool open;
    gyroDev_t gyro;
    accDev_t acc;
    uint8_t whoAmI;
    uint32_t regClockHz;   // register access
    uint32_t readClockHz;  // sensor data
    uint32_t maxClockHz;   // 0: no cap
} imuDev_t;

static imuDev_t imuDevs[IMU_DEV_COUNT];

// As Betaflight's gyroBuf (sensors/gyro_init.c): the driver's SPI buffers
static DMA_DATA uint8_t imuBuf[IMU_DEV_COUNT][2][IMU_BUF_SIZE / 2] __attribute__((aligned(4)));

static imuDev_t *imuDevGet(int handle)
{
    if (handle < 0 || handle >= IMU_DEV_COUNT || !imuDevs[handle].open) {
        return NULL;
    }
    return &imuDevs[handle];
}

static void imuDevClock(imuDev_t *d, uint32_t hz)
{
    if (d->maxClockHz && hz > d->maxClockHz) {
        hz = d->maxClockHz;
    }
    spiSetClkDivisor(&d->gyro.dev, spiCalculateDivider(hz));
}

static bool isBmi270(const imuDev_t *d)
{
    return d->gyro.mpuDetectionResult.sensor == BMI_270_SPI;
}

static uint8_t regRead(imuDev_t *d, uint8_t reg)
{
    imuDevClock(d, d->regClockHz);
    uint8_t value;
    if (isBmi270(d)) {
        // A BMI270 SPI read returns a dummy byte before the register's
        // (Betaflight accgyro_spi_bmi270.c bmi270RegisterRead())
        uint8_t data[2] = { 0, 0 };
        value = spiReadRegMskBufRB(&d->gyro.dev, reg, data, 2) ? data[1] : 0;
    } else {
        value = spiReadRegMsk(&d->gyro.dev, reg);
    }
    imuDevClock(d, d->readClockHz);
    return value;
}

static void regWrite(imuDev_t *d, uint8_t reg, uint8_t value)
{
    imuDevClock(d, d->regClockHz);
    spiWriteReg(&d->gyro.dev, reg, value);
    imuDevClock(d, d->readClockHz);
}

static bool isIcm426xx(const imuDev_t *d)
{
    switch (d->gyro.mpuDetectionResult.sensor) {
    case ICM_42605_SPI:
    case ICM_42688P_SPI:
    case IIM_42653_SPI:
        return true;
    default:
        return false;
    }
}

/* ---- ICM-426xx ------------------------------------------------------------
 * Registers: ICM-42688-P datasheet DS-000347 rev 1.6, section 14.
 */
#define ICM_REG_BANK_SEL        0x76
#define ICM_B0_INTF_CONFIG1     0x4D
#define ICM_B0_PWR_MGMT0        0x4E
#define ICM_B0_GYRO_CONFIG0     0x4F
#define ICM_B0_ACCEL_CONFIG0    0x50
#define ICM_B0_GYRO_CONFIG1     0x51
#define ICM_B0_GYRO_ACCEL_CONFIG0 0x52
#define ICM_B0_ACCEL_CONFIG1    0x53
#define ICM_B0_INT_SOURCE0      0x65
#define ICM_B1_GYRO_CONFIG_STATIC2 0x0B
#define ICM_B1_GYRO_CONFIG_STATIC3 0x0C
#define ICM_B1_GYRO_CONFIG_STATIC4 0x0D
#define ICM_B1_GYRO_CONFIG_STATIC5 0x0E
#define ICM_B2_ACCEL_CONFIG_STATIC2 0x03
#define ICM_B2_ACCEL_CONFIG_STATIC3 0x04
#define ICM_B2_ACCEL_CONFIG_STATIC4 0x05

#define ICM_PWR_OFF             0x00
#define ICM_PWR_GYRO_ACCEL_LN   0x0F    // gyro and accel low noise, temperature on
#define ICM_AFSR_MASK           0xC0
#define ICM_AFSR_DISABLE        0x40
#define ICM_INT_SOURCE0_RESET   0x10    // UI_FSYNC_INT1_EN: data ready not on INT1
#define ICM_INT_SOURCE0_DRDY    0x08    // UI_DRDY_INT1_EN
#define ICM_GYRO_NF_AAF_DIS     0x03    // GYRO_CONFIG_STATIC2: GYRO_AAF_DIS, GYRO_NF_DIS
#define ICM_ACCEL_AAF_DIS       0x01    // ACCEL_CONFIG_STATIC2

typedef struct icmPreset_s {
    uint16_t gyroOdrHz;
    uint16_t accOdrHz;
    uint8_t gyroAafDelt;
    uint8_t gyroAafBitshift;
    uint16_t gyroAafDeltSqr;
    uint8_t accAafDelt;
    uint8_t accAafBitshift;
    uint16_t accAafDeltSqr;
    uint8_t uiBwGyro;       // GYRO_ACCEL_CONFIG0 bandwidth codes, 15 low latency
    uint8_t uiBwAcc;
    uint8_t uiOrderGyro;    // UI filter order, 1 or 2
    uint8_t uiOrderAcc;
} icmPreset_t;

#define IMU_PRESET_BALANCED     2

/* BALANCED's rates: Betaflight's driver divides its 8 kHz by the gyro's
 * mpuDividerDrops + 1 and gives the accelerometer the gyro's rate. INav runs
 * this family at 4 kHz, read once per 2 kHz PID loop.
 */
#define ICM_BALANCED_DIVIDER_DROPS 1
#define ICM_BALANCED_ODR_HZ     4000

static const icmPreset_t icmPresets[] = {
    {1000, 1000,  6, 10, 0x0024,  4, 11, 0x0010,  15, 15, 1, 1},  // SAFE
    {4000, 1000,  6, 10, 0x0024,  4, 11, 0x0010,  15, 15, 1, 1},  // SMOOTH
    // BALANCED: rates only, the filters are Betaflight's (icmApplyBalanced())
    {.gyroOdrHz = ICM_BALANCED_ODR_HZ, .accOdrHz = ICM_BALANCED_ODR_HZ},
    {8000, 1000,  7, 10, 0x0031,  4, 11, 0x0010,  15, 15, 1, 1},  // ACRO
};

// ODR codes, DS-000347 section 14.37
static uint8_t icmOdrCode(uint16_t hz)
{
    switch (hz) {
    case 8000: return 0x03;
    case 4000: return 0x04;
    case 2000: return 0x05;
    case 1000: return 0x06;
    case 200:  return 0x07;
    default:   return 0;
    }
}

static void icmBank(imuDev_t *d, uint8_t bank)
{
    regWrite(d, ICM_REG_BANK_SEL, bank & 7);
}

static void icmRmw(imuDev_t *d, uint8_t reg, uint8_t clear, uint8_t set)
{
    regWrite(d, reg, (uint8_t)((regRead(d, reg) & ~clear) | set));
}

static bool icmApplyPreset(imuDev_t *d, const icmPreset_t *p)
{
    const uint8_t gyroOdr = icmOdrCode(p->gyroOdrHz);
    const uint8_t accOdr = icmOdrCode(p->accOdrHz);
    if (!gyroOdr || !accOdr) {
        return false;
    }

    icmBank(d, 0);
    regWrite(d, ICM_B0_PWR_MGMT0, ICM_PWR_OFF);
    delay(1);

    // Gyro anti-alias filter on, notch filter off (GYRO_NF_DIS)
    icmBank(d, 1);
    regWrite(d, ICM_B1_GYRO_CONFIG_STATIC2, 0x01);
    /* The preset's anti-alias values are the ICM-42688-P's (DS-000347
     * section 5.3). The ICM-42605 decodes them to a lower corner, so it keeps
     * the values Betaflight's set-up wrote for it (icm426xxGyroInit(),
     * aafLUT42605: delt 21, about 249 Hz) in every preset.
     */
    if (d->gyro.mpuDetectionResult.sensor != ICM_42605_SPI) {
        regWrite(d, ICM_B1_GYRO_CONFIG_STATIC3, p->gyroAafDelt);
        regWrite(d, ICM_B1_GYRO_CONFIG_STATIC4, p->gyroAafDeltSqr & 0xFF);
        regWrite(d, ICM_B1_GYRO_CONFIG_STATIC5, (uint8_t)((p->gyroAafBitshift << 4) | ((p->gyroAafDeltSqr >> 8) & 0x0F)));
    }

    /* Bit 0 of ACCEL_CONFIG_STATIC2 is ACCEL_AAF_DIS: these presets set it,
     * so the accel anti-alias filter is off.
     */
    icmBank(d, 2);
    regWrite(d, ICM_B2_ACCEL_CONFIG_STATIC2, (uint8_t)((p->accAafDelt << 1) | 0x01));
    regWrite(d, ICM_B2_ACCEL_CONFIG_STATIC3, p->accAafDeltSqr & 0xFF);
    regWrite(d, ICM_B2_ACCEL_CONFIG_STATIC4, (uint8_t)((p->accAafBitshift << 4) | ((p->accAafDeltSqr >> 8) & 0x0F)));

    // UI filters: bandwidth, then order (1st order code 0, 2nd order 1)
    icmBank(d, 0);
    regWrite(d, ICM_B0_GYRO_ACCEL_CONFIG0, (uint8_t)((p->uiBwAcc << 4) | p->uiBwGyro));
    icmRmw(d, ICM_B0_GYRO_CONFIG1, 0x0C, (uint8_t)((p->uiOrderGyro == 1 ? 0 : 1) << 2));
    icmRmw(d, ICM_B0_ACCEL_CONFIG1, 0x18, (uint8_t)((p->uiOrderAcc == 1 ? 0 : 1) << 3));

    icmRmw(d, ICM_B0_INTF_CONFIG1, ICM_AFSR_MASK, ICM_AFSR_DISABLE);

    regWrite(d, ICM_B0_PWR_MGMT0, ICM_PWR_GYRO_ACCEL_LN);
    delay(1);

    // Output data rates, then full-scale ranges 2000 dps / 16 g (FS_SEL 0)
    icmRmw(d, ICM_B0_GYRO_CONFIG0, 0x0F, gyroOdr);
    icmRmw(d, ICM_B0_ACCEL_CONFIG0, 0x0F, accOdr);
    icmRmw(d, ICM_B0_GYRO_CONFIG0, 0xE0, 0);
    icmRmw(d, ICM_B0_ACCEL_CONFIG0, 0xE0, 0);
    delay(50);

    // Read back what the preset depends on
    bool ok = regRead(d, ICM_B0_GYRO_CONFIG0) == gyroOdr &&
              regRead(d, ICM_B0_ACCEL_CONFIG0) == accOdr &&
              (regRead(d, ICM_B0_INTF_CONFIG1) & ICM_AFSR_MASK) == ICM_AFSR_DISABLE;
    icmBank(d, 1);
    ok = ok && (regRead(d, ICM_B1_GYRO_CONFIG_STATIC2) & 0x01);
    icmBank(d, 2);
    ok = ok && (regRead(d, ICM_B2_ACCEL_CONFIG_STATIC2) & 0x01);
    icmBank(d, 0);
    return ok;
}

/* BALANCED: a soft reset (Betaflight's detect), then Betaflight's set-up, so
 * the chip ends as after power-on whichever preset was on it. The set-up
 * writes the anti-alias filters per chip (gyro and accelerometer, about
 * 258 Hz; ICM-42605 249 Hz), the low latency UI bandwidth, FS_SEL 0 and the
 * rates. The UI filter order and the gyro notch filter keep their reset
 * values, as in Betaflight and INav.
 */
static bool icmApplyBalanced(imuDev_t *d)
{
    gyroDev_t *gyro = &d->gyro;

    // Data ready stays routed to INT1, or not, as the caller left it
    icmBank(d, 0);
    const uint8_t intSource0 = regRead(d, ICM_B0_INT_SOURCE0);

    imuDevClock(d, d->regClockHz);
    if (icm426xxSpiDetect(&gyro->dev) != gyro->mpuDetectionResult.sensor) {
        imuDevClock(d, d->readClockHz);
        return false;
    }
    gyro->mpuDividerDrops = ICM_BALANCED_DIVIDER_DROPS;
    gyro->initFn(gyro);
    regWrite(d, ICM_B0_INT_SOURCE0, intSource0);

    // Read back the rates and ranges, and that no filter is bypassed
    const uint8_t odr = icmOdrCode(ICM_BALANCED_ODR_HZ);
    bool ok = regRead(d, ICM_B0_GYRO_CONFIG0) == odr &&
              regRead(d, ICM_B0_ACCEL_CONFIG0) == odr &&
              (regRead(d, ICM_B0_INTF_CONFIG1) & ICM_AFSR_MASK) == ICM_AFSR_DISABLE;
    icmBank(d, 1);
    ok = ok && !(regRead(d, ICM_B1_GYRO_CONFIG_STATIC2) & ICM_GYRO_NF_AAF_DIS);
    icmBank(d, 2);
    ok = ok && !(regRead(d, ICM_B2_ACCEL_CONFIG_STATIC2) & ICM_ACCEL_AAF_DIS);
    icmBank(d, 0);
    return ok;
}

/* ---- MPU-6000, ICM-206xx, MPU-9250 ---------------------------------------- */
#define MPU_REG_SMPLRT_DIV      0x19
#define MPU_REG_CONFIG          0x1A
#define MPU_REG_GYRO_CONFIG     0x1B
#define MPU_REG_ACCEL_CONFIG    0x1C
#define MPU_REG_ACCEL_CONFIG2   0x1D    // ICM-206xx, MPU-9250
#define MPU_REG_INT_ENABLE      0x38
#define MPU_REG_WHO_AM_I        0x75

typedef struct mpuPreset_s {
    uint8_t dlpfGyro;       // CONFIG DLPF_CFG
    uint8_t dlpfAcc;        // ACCEL_CONFIG2 A_DLPF_CFG (not on the MPU-6000)
    uint8_t smplrtDiv;
    uint16_t gyroOdrHz;
    uint16_t accOdrHz;
} mpuPreset_t;

// RM-MPU-6000A-00 rev 4.2 section 4.3: accel output 1 kHz
static const mpuPreset_t mpu6000Presets[] = {
    {2, 0, 0, 1000, 1000},  // SAFE: DLPF 98 Hz, 1 kHz
    {1, 0, 0, 1000, 1000},  // SMOOTH: DLPF 188 Hz, 1 kHz
    {0, 0, 1, 4000, 1000},  // BALANCED: DLPF 256 Hz, 8 kHz / 2
    {0, 0, 0, 8000, 1000},  // ACRO: DLPF 256 Hz, 8 kHz
};

// ICM-206xx and MPU-9250: the same codes
static const mpuPreset_t icm206xxPresets[] = {
    {2, 2, 0, 1000, 1000},  // SAFE: DLPF about 92 Hz, 1 kHz
    {1, 1, 0, 1000, 1000},  // SMOOTH: DLPF about 176 Hz, 1 kHz
    {0, 0, 0, 8000, 1000},  // BALANCED: DLPF 250 Hz, 8 kHz
    {0, 0, 0, 8000, 1000},  // ACRO
};

static bool mpuApplyPreset(imuDev_t *d, const mpuPreset_t *p, bool hasAccelConfig2)
{
    regWrite(d, MPU_REG_CONFIG, p->dlpfGyro);
    delayMicroseconds(15);
    if (hasAccelConfig2) {
        regWrite(d, MPU_REG_ACCEL_CONFIG2, p->dlpfAcc);
        delayMicroseconds(15);
    }
    regWrite(d, MPU_REG_SMPLRT_DIV, p->smplrtDiv);
    delayMicroseconds(15);
    regWrite(d, MPU_REG_GYRO_CONFIG, INV_FSR_2000DPS << 3);
    delayMicroseconds(15);
    regWrite(d, MPU_REG_ACCEL_CONFIG, INV_FSR_16G << 3);
    delayMicroseconds(15);
    delay(50);
    return true;
}

/* ---- BMI270 ---------------------------------------------------------------
 * Registers: BMI270 datasheet BST-BMI270-DS000-08, section 5.2. The rates and
 * filters are Betaflight's set-up (gyro 3200 Hz, accelerometer 800 Hz) under
 * every preset: no BMI270 configuration has flown, so there is none to keep.
 */
#define BMI_REG_CHIP_ID         0x00
#define BMI_REG_ACC_RANGE       0x41    // acc_range 1:0, 0 2 g ... 3 16 g
#define BMI_REG_GYR_RANGE       0x43    // gyr_range 2:0, 0 2000 dps ... 3 250 dps
#define BMI_REG_INT_MAP_DATA    0x58
#define BMI_GYR_RANGE_MASK      0x07    // bit 3 ois_range left as Betaflight sets it
#define BMI_INT_MAP_DATA_RESET  0x00
#define BMI_INT_MAP_DATA_DRDY_INT1 0x04
#define BMI_GYRO_ODR_HZ         3200
#define BMI_ACC_ODR_HZ          800

// Betaflight writes each BMI270 register with a 1 ms wait after it
// (bmi270RegisterWrite()); the datasheet asks 2 us in normal mode (section 4.2)
static void bmiWrite(imuDev_t *d, uint8_t reg, uint8_t value)
{
    regWrite(d, reg, value);
    delay(1);
}

static void bmiSetGyroRange(imuDev_t *d, uint8_t code)
{
    bmiWrite(d, BMI_REG_GYR_RANGE,
             (uint8_t)((regRead(d, BMI_REG_GYR_RANGE) & ~BMI_GYR_RANGE_MASK) | code));
}

static bool bmiApplyPreset(imuDev_t *d)
{
    bmiSetGyroRange(d, 0);              // 2000 dps
    bmiWrite(d, BMI_REG_ACC_RANGE, 3);  // 16 g
    return (regRead(d, BMI_REG_GYR_RANGE) & BMI_GYR_RANGE_MASK) == 0 &&
           regRead(d, BMI_REG_ACC_RANGE) == 3;
}

/* ---- interface ------------------------------------------------------------ */

static void presetRates(const imuDev_t *d, uint8_t preset, uint16_t *gyroOdrHz, uint16_t *accOdrHz)
{
    if (isBmi270(d)) {
        *gyroOdrHz = BMI_GYRO_ODR_HZ;
        *accOdrHz = BMI_ACC_ODR_HZ;
    } else if (isIcm426xx(d)) {
        *gyroOdrHz = icmPresets[preset].gyroOdrHz;
        *accOdrHz = icmPresets[preset].accOdrHz;
    } else if (d->gyro.mpuDetectionResult.sensor == MPU_60x0_SPI) {
        *gyroOdrHz = mpu6000Presets[preset].gyroOdrHz;
        *accOdrHz = mpu6000Presets[preset].accOdrHz;
    } else {
        *gyroOdrHz = icm206xxPresets[preset].gyroOdrHz;
        *accOdrHz = icm206xxPresets[preset].accOdrHz;
    }
}

bool imuDevPresetRates(int handle, uint8_t preset, uint16_t *gyroOdrHz, uint16_t *accOdrHz)
{
    const imuDev_t *d = imuDevGet(handle);
    if (!d || preset > 3 || !gyroOdrHz || !accOdrHz) {
        return false;
    }
    presetRates(d, preset, gyroOdrHz, accOdrHz);
    return true;
}

bool imuDevApplyPreset(int handle, uint8_t preset, uint16_t *gyroOdrHz, uint16_t *accOdrHz)
{
    imuDev_t *d = imuDevGet(handle);
    if (!d || preset > 3) {
        return false;
    }

    bool ok;
    if (isBmi270(d)) {
        ok = bmiApplyPreset(d);
    } else if (isIcm426xx(d)) {
        ok = preset == IMU_PRESET_BALANCED ? icmApplyBalanced(d) : icmApplyPreset(d, &icmPresets[preset]);
    } else if (d->gyro.mpuDetectionResult.sensor == MPU_60x0_SPI) {
        ok = mpuApplyPreset(d, &mpu6000Presets[preset], false);
    } else {
        ok = mpuApplyPreset(d, &icm206xxPresets[preset], true);
    }
    if (ok && gyroOdrHz && accOdrHz) {
        presetRates(d, preset, gyroOdrHz, accOdrHz);
    }
    return ok;
}

bool imuDevSetGyroFsr(int handle, uint8_t fsr)
{
    imuDev_t *d = imuDevGet(handle);
    if (!d || fsr > 3) {
        return false;
    }
    if (isBmi270(d)) {
        bmiSetGyroRange(d, (uint8_t)(3 - fsr));
    } else if (isIcm426xx(d)) {
        // FS_SEL: 0 2000 dps ... 3 250 dps
        icmBank(d, 0);
        icmRmw(d, ICM_B0_GYRO_CONFIG0, 0xE0, (uint8_t)((3 - fsr) << 5));
    } else {
        regWrite(d, MPU_REG_GYRO_CONFIG, (uint8_t)(fsr << 3));
        delayMicroseconds(15);
    }
    return true;
}

bool imuDevSetAccFsr(int handle, uint8_t fsr)
{
    imuDev_t *d = imuDevGet(handle);
    if (!d || fsr > 3) {
        return false;
    }
    if (isBmi270(d)) {
        bmiWrite(d, BMI_REG_ACC_RANGE, fsr);
    } else if (isIcm426xx(d)) {
        // FS_SEL: 0 16 g ... 3 2 g
        icmBank(d, 0);
        icmRmw(d, ICM_B0_ACCEL_CONFIG0, 0xE0, (uint8_t)((3 - fsr) << 5));
    } else {
        regWrite(d, MPU_REG_ACCEL_CONFIG, (uint8_t)(fsr << 3));
        delayMicroseconds(15);
    }
    return true;
}

void imuDevSetDataReadyInt(int handle, bool enable)
{
    imuDev_t *d = imuDevGet(handle);
    if (!d) {
        return;
    }
    if (isBmi270(d)) {
        bmiWrite(d, BMI_REG_INT_MAP_DATA, enable ? BMI_INT_MAP_DATA_DRDY_INT1 : BMI_INT_MAP_DATA_RESET);
    } else if (isIcm426xx(d)) {
        icmBank(d, 0);
        regWrite(d, ICM_B0_INT_SOURCE0, enable ? ICM_INT_SOURCE0_DRDY : 0x00);
    } else {
        regWrite(d, MPU_REG_INT_ENABLE, enable ? MPU_RF_DATA_RDY_EN : 0x00);
        delayMicroseconds(15);
    }
}

uint8_t imuDevReadReg(int handle, uint8_t reg)
{
    imuDev_t *d = imuDevGet(handle);
    return d ? regRead(d, reg) : 0;
}

void imuDevWriteReg(int handle, uint8_t reg, uint8_t value)
{
    imuDev_t *d = imuDevGet(handle);
    if (d) {
        regWrite(d, reg, value);
    }
}

bool imuDevRead(int handle, int16_t accGyro[6])
{
    imuDev_t *d = imuDevGet(handle);
    if (!d) {
        return false;
    }
    if (!d->acc.readFn(&d->acc) || !d->gyro.readFn(&d->gyro)) {
        return false;
    }
    accGyro[0] = d->acc.ADCRaw[X];
    accGyro[1] = d->acc.ADCRaw[Y];
    accGyro[2] = d->acc.ADCRaw[Z];
    accGyro[3] = d->gyro.gyroADCRaw[X];
    accGyro[4] = d->gyro.gyroADCRaw[Y];
    accGyro[5] = d->gyro.gyroADCRaw[Z];
    return true;
}

uint8_t imuDevWhoAmI(int handle)
{
    const imuDev_t *d = imuDevGet(handle);
    return d ? d->whoAmI : 0;
}

const char *imuDevName(int handle)
{
    const imuDev_t *d = imuDevGet(handle);
    if (!d) {
        return "none";
    }
    switch (d->gyro.mpuDetectionResult.sensor) {
    case MPU_60x0_SPI:   return "MPU6000";
    case MPU_9250_SPI:   return d->whoAmI == MPU9255_WHO_AM_I_CONST ? "MPU9255" : "MPU9250";
    case ICM_20601_SPI:  return "ICM20601";
    case ICM_20602_SPI:  return "ICM20602";
    case ICM_20608_SPI:  return "ICM20608G";
    case ICM_20689_SPI:  return "ICM20689";
    case ICM_42605_SPI:  return "ICM42605";
    case ICM_42688P_SPI: return "ICM42688P";
    case IIM_42653_SPI:  return "IIM42653";
    case BMI_270_SPI:    return "BMI270";
    default:             return "UNKNOWN";
    }
}

// Betaflight sensors/gyro_init.c gyroDetect(), for the drivers carried here
static gyroHardware_e imuGyroDetect(gyroDev_t *gyro)
{
    if (mpu6000SpiGyroDetect(gyro)) {
        return GYRO_MPU6000;
    }
    if (mpu9250SpiGyroDetect(gyro)) {
        return GYRO_MPU9250;
    }
    if (icm20689SpiGyroDetect(gyro)) {
        switch (gyro->mpuDetectionResult.sensor) {
        case ICM_20601_SPI: return GYRO_ICM20601;
        case ICM_20602_SPI: return GYRO_ICM20602;
        case ICM_20608_SPI: return GYRO_ICM20608G;
        default:            return GYRO_ICM20689;
        }
    }
    if (bmi270SpiGyroDetect(gyro)) {
        return GYRO_BMI270;
    }
    if (icm426xxSpiGyroDetect(gyro)) {
        switch (gyro->mpuDetectionResult.sensor) {
        case ICM_42605_SPI: return GYRO_ICM42605;
        case IIM_42653_SPI: return GYRO_IIM42653;
        default:            return GYRO_ICM42688P;
        }
    }
    return GYRO_NONE;
}

// Betaflight sensors/acceleration_init.c accDetect(), for the drivers carried here
static bool imuAccDetect(accDev_t *acc)
{
    return mpu6000SpiAccDetect(acc) || mpu9250SpiAccDetect(acc) ||
           icm20689SpiAccDetect(acc) || bmi270SpiAccDetect(acc) ||
           icm426xxSpiAccDetect(acc);
}

int imuDevOpen(int handle, SPI_TypeDef *instance, PinName mosi, PinName miso,
               PinName sclk, PinName cs, uint32_t maxClockHz, uint8_t preset)
{
    if (!instance || mosi == NC || miso == NC || sclk == NC || cs == NC || preset > 3) {
        return IMU_DEV_ERR_ARG;
    }

    if (handle < 0 || handle >= IMU_DEV_COUNT) {
        handle = -1;
        for (int i = 0; i < IMU_DEV_COUNT; i++) {
            if (!imuDevs[i].open) {
                handle = i;
                break;
            }
        }
        if (handle < 0) {
            return IMU_DEV_ERR_FULL;
        }
    }
    imuDev_t *d = &imuDevs[handle];
    memset(d, 0, sizeof(*d));

    if (!bfBusSpiInit(instance, mosi, miso, sclk)) {
        return IMU_DEV_ERR_BUS;
    }

    const gyroDeviceConfig_t config = {
        .index = (int8_t)handle,
        .busType = BUS_TYPE_SPI,
        .spiBus = SPI_DEV_TO_CFG(spiDeviceByInstance((const spiResource_t *)instance)),
        .csnTag = bfBusIoTag(cs),
        .extiTag = IO_TAG_NONE,
        .alignment = ALIGN_DEFAULT,
    };

    gyroDev_t *gyro = &d->gyro;
    accDev_t *acc = &d->acc;

    // gyroPreInit(), gyroDetectSensor()
    mpuPreInit(&config);
    if (!mpuDetect(gyro, &config)) {
        return IMU_DEV_ERR_NOT_FOUND;
    }
    gyro->gyroHardware = imuGyroDetect(gyro);
    if (gyro->gyroHardware == GYRO_NONE) {
        return IMU_DEV_ERR_NOT_FOUND;
    }

    switch (gyro->mpuDetectionResult.sensor) {
    case MPU_60x0_SPI:
    case MPU_9250_SPI:
        // RM-MPU-6000A-00 rev 4.2 section 3: registers at 1 MHz, sensor data at 20 MHz
        d->regClockHz = 1000000;
        d->readClockHz = 20000000;
        break;
    case ICM_42605_SPI:
    case ICM_42688P_SPI:
    case IIM_42653_SPI:
        d->regClockHz = d->readClockHz = 24000000;
        break;
    case BMI_270_SPI:
        // Betaflight accgyro_spi_bmi270.c BMI270_MAX_SPI_CLK_HZ
        d->regClockHz = d->readClockHz = 10000000;
        break;
    default:
        d->regClockHz = d->readClockHz = 8000000;
        break;
    }

    // gyroInit(), gyroInitSensor()
    gyro->dev.txBuf = imuBuf[handle][0];
    gyro->dev.rxBuf = imuBuf[handle][1];
    spiDmaEnable(&gyro->dev, false);
    gyro->gyro_high_fsr = false;
    gyro->gyroAlign = (sensor_align_e)config.alignment;
    gyro->mpuIntExtiTag = config.extiTag;
    gyro->hardware_lpf = gyroConfig()->gyro_hardware_lpf;
    gyro->gyroSampleRateHz = gyroSetSampleRate(gyro);
    (void)bfFailureModeTake();
    gyro->initFn(gyro);
    if (bfFailureModeTake() >= 0) {
        return IMU_DEV_ERR_INIT;
    }

    // accInit()
    acc->gyro = gyro;
    acc->mpuDetectionResult = gyro->mpuDetectionResult;
    acc->acc_high_fsr = false;
    acc->accAlign = (sensor_align_e)config.alignment;
    if (!imuAccDetect(acc)) {
        return IMU_DEV_ERR_NO_ACC;
    }
    acc->acc_1G = 256;
    acc->initFn(acc);
    acc->acc_1G_rec = 1.0f / acc->acc_1G;

    // The gyro task's first read: no data-ready interrupt, so polled reads
    gyro->readFn(gyro);

    d->maxClockHz = maxClockHz;
    d->open = true;
    imuDevClock(d, d->readClockHz);

    if (isIcm426xx(d)) {
        /* Betaflight's set-up routes data ready to INT1 (INT_SOURCE0
         * UI_DRDY_INT1_EN) for its gyro sync; here INT1 is off until the
         * caller enables it (imuDevSetDataReadyInt()), INT_SOURCE0 at its
         * reset value
         */
        icmBank(d, 0);
        regWrite(d, ICM_B0_INT_SOURCE0, ICM_INT_SOURCE0_RESET);
    } else if (isBmi270(d)) {
        /* Betaflight's set-up maps data ready to INT1 (INT_MAP_DATA
         * drdy_int1); as for the ICM-426xx, INT1 carries it only once the
         * caller enables it. INT1_IO_CTRL keeps Betaflight's push-pull output.
         */
        bmiWrite(d, BMI_REG_INT_MAP_DATA, BMI_INT_MAP_DATA_RESET);
    }
    d->whoAmI = regRead(d, isBmi270(d) ? BMI_REG_CHIP_ID : MPU_REG_WHO_AM_I);

    if (!imuDevApplyPreset(handle, preset, NULL, NULL)) {
        d->open = false;
        return IMU_DEV_ERR_INIT;
    }
    return handle;
}
