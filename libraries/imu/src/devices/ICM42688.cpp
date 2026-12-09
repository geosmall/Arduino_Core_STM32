/*
 * This file is part of Arduino_Core_STM32 IMU library.
 *
 * This software is derived from Betaflight and is subject to the
 * GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option)
 * any later version.
 *
 * Original Betaflight source:
 * https://github.com/betaflight/betaflight/blob/master/src/main/drivers/accgyro/accgyro_spi_icm426xx.c
 * Copyright: Betaflight contributors
 * License: GPLv3
 *
 * Arduino integration pattern from Madflight (MIT):
 * https://github.com/qqqlab/madflight
 *
 * Modifications for Arduino (2024):
 * - C++ class with factory pattern (madflight approach)
 * - DeviceBus abstraction for SPI/I2C portability
 * - Constructor-based initialization
 * - Removed Betaflight framework dependencies
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software. If not, see <http://www.gnu.org/licenses/>.
 */

#include <Arduino.h>
#include "ICM42688.h"

// Register definitions and constants
#define ICM426XX_MAX_SPI_CLK_HZ 24000000

#define MPU_RA_WHO_AM_I         0x75

#define ICM42605_WHO_AM_I_CONST             (0x42)
#define ICM42688P_WHO_AM_I_CONST            (0x47)
#define IIM42653_WHO_AM_I_CONST             (0x56)

#define ICM_42605_SPI ICM42605_WHO_AM_I_CONST
#define ICM_42688P_SPI ICM42688P_WHO_AM_I_CONST
#define IIM_42653_SPI IIM42653_WHO_AM_I_CONST

#define ICM426XX_RA_REG_BANK_SEL                    0x76
#define ICM426XX_BANK_SELECT0                       0x00
#define ICM426XX_BANK_SELECT1                       0x01
#define ICM426XX_BANK_SELECT2                       0x02

// Fix for stalls in gyro output. See https://github.com/ArduPilot/ardupilot/pull/25332
#define ICM426XX_INTF_CONFIG1                       0x4D
#define ICM426XX_INTF_CONFIG1_AFSR_MASK             0xC0
#define ICM426XX_INTF_CONFIG1_AFSR_DISABLE          0x40

#define ICM426XX_RA_PWR_MGMT0                       0x4E  // User Bank 0
#define ICM426XX_PWR_MGMT0_ACCEL_MODE_LN            (3 << 0)
#define ICM426XX_PWR_MGMT0_GYRO_MODE_LN             (3 << 2)
#define ICM426XX_PWR_MGMT0_GYRO_ACCEL_MODE_OFF      ((0 << 0) | (0 << 2))
#define ICM426XX_PWR_MGMT0_TEMP_DISABLE_OFF         (0 << 5)

#define ICM426XX_RA_GYRO_CONFIG0                    0x4F
#define ICM426XX_RA_ACCEL_CONFIG0                   0x50

// Registers for gyro and acc Anti-Alias Filter
#define ICM426XX_RA_GYRO_CONFIG_STATIC3             0x0C  // User Bank 1
#define ICM426XX_RA_GYRO_CONFIG_STATIC4             0x0D  // User Bank 1
#define ICM426XX_RA_GYRO_CONFIG_STATIC5             0x0E  // User Bank 1
#define ICM426XX_RA_ACCEL_CONFIG_STATIC2            0x03  // User Bank 2
#define ICM426XX_RA_ACCEL_CONFIG_STATIC3            0x04  // User Bank 2
#define ICM426XX_RA_ACCEL_CONFIG_STATIC4            0x05  // User Bank 2

// Register & setting for gyro and acc UI Filter
#define ICM426XX_RA_GYRO_ACCEL_CONFIG0              0x52  // User Bank 0
#define ICM426XX_ACCEL_UI_FILT_BW_LOW_LATENCY       (15 << 4)
#define ICM426XX_GYRO_UI_FILT_BW_LOW_LATENCY        (15 << 0)

#define ICM426XX_RA_ACCEL_DATA_X1                   0x1F  // User Bank 0

#define ICM426XX_RA_INT_CONFIG                      0x14  // User Bank 0
#define ICM426XX_INT1_MODE_PULSED                   (0 << 2)
#define ICM426XX_INT1_DRIVE_CIRCUIT_PP              (1 << 1)
#define ICM426XX_INT1_POLARITY_ACTIVE_HIGH          (1 << 0)

#define ICM426XX_RA_INT_CONFIG0                     0x63  // User Bank 0
#define ICM426XX_UI_DRDY_INT_CLEAR_ON_SBR           ((0 << 5) | (0 << 4))

#define ICM426XX_RA_INT_CONFIG1                     0x64   // User Bank 0
#define ICM426XX_INT_ASYNC_RESET_BIT                4
#define ICM426XX_INT_TDEASSERT_DISABLE_BIT          5
#define ICM426XX_INT_TDEASSERT_DISABLED             (1 << ICM426XX_INT_TDEASSERT_DISABLE_BIT)
#define ICM426XX_INT_TPULSE_DURATION_BIT            6
#define ICM426XX_INT_TPULSE_DURATION_8              (1 << ICM426XX_INT_TPULSE_DURATION_BIT)

#define ICM426XX_RA_INT_SOURCE0                     0x65  // User Bank 0
#define ICM426XX_UI_DRDY_INT1_EN_ENABLED            (1 << 3)

#define ICM426XX_RA_INTF_CONFIG0                    0x4C  // User Bank 0
#define ICM426XX_INTF_CONFIG0_LITTLE_ENDIAN         0x00  // select little endian data mode

// Output data rate configurations
typedef enum {
    ODR_CONFIG_8K = 0,
    ODR_CONFIG_4K,
    ODR_CONFIG_2K,
    ODR_CONFIG_1K,
    ODR_CONFIG_COUNT
} odrConfig_e;

// Anti-alias filter configurations
typedef enum {
    AAF_CONFIG_258HZ = 0,
    AAF_CONFIG_536HZ,
    AAF_CONFIG_997HZ,
    AAF_CONFIG_1962HZ,
    AAF_CONFIG_COUNT
} aafConfig_e;

typedef struct {
    uint8_t delt;
    uint16_t deltSqr;
    uint8_t bitshift;
} aafConfig_t;

// Possible output data rates (ODRs)
static uint8_t odrLUT[ODR_CONFIG_COUNT] = {
    [ODR_CONFIG_8K] = 3,
    [ODR_CONFIG_4K] = 4,
    [ODR_CONFIG_2K] = 5,
    [ODR_CONFIG_1K] = 6,
};

// ODR field code for a rate in Hz (GYRO_CONFIG0/ACCEL_CONFIG0 bits 3:0,
// datasheet DS-000347 section 5.6); 0 (reserved) for an unsupported rate.
// 8k-1k from odrLUT (Betaflight's); 200 Hz, which Betaflight does not use,
// from the datasheet (BALANCED's accelerometer rate)
static constexpr uint8_t ICM426XX_ODR_200HZ = 0x07;

static uint8_t odrCode(uint16_t odr_hz) {
    switch (odr_hz) {
    case 8000: return odrLUT[ODR_CONFIG_8K];
    case 4000: return odrLUT[ODR_CONFIG_4K];
    case 2000: return odrLUT[ODR_CONFIG_2K];
    case 1000: return odrLUT[ODR_CONFIG_1K];
    case 200:  return ICM426XX_ODR_200HZ;
    default:   return 0;
    }
}

// Possible gyro Anti-Alias Filter (AAF) cutoffs for ICM-42688P
static aafConfig_t aafLUT42688[AAF_CONFIG_COUNT] = {
    [AAF_CONFIG_258HZ]  = {  6,   36, 10 },
    [AAF_CONFIG_536HZ]  = { 12,  144,  8 },
    [AAF_CONFIG_997HZ]  = { 21,  440,  6 },
    [AAF_CONFIG_1962HZ] = { 37, 1376,  4 },
};

// Possible gyro Anti-Alias Filter (AAF) cutoffs for ICM-42605
static aafConfig_t aafLUT42605[AAF_CONFIG_COUNT] = {
    [AAF_CONFIG_258HZ]  = { 21,  440,  6 }, // actually 249 Hz
    [AAF_CONFIG_536HZ]  = { 39, 1536,  4 }, // actually 524 Hz
    [AAF_CONFIG_997HZ]  = { 63, 3968,  3 }, // actually 995 Hz
    [AAF_CONFIG_1962HZ] = { 63, 3968,  3 }, // 995 Hz is the max cutoff on the 42605
};

// =============================================================================
// Preset-Based Configuration (imu_hal.md alignment)
// =============================================================================

/**
 * @brief Complete preset configuration structure
 *
 * Encapsulates all settings for a given preset: ODR, FSR, AAF, UI filters.
 * Values from imu_hal.md lines 42-58.
 */
struct ICM42688PresetConfig {
    // ODR Configuration
    uint16_t gyro_odr_hz;      // 1k, 2k, 4k or 8k
    uint16_t accel_odr_hz;     // 1k, or 200 (BALANCED)

    // FSR (always same per imu_hal.md)
    uint16_t gyro_fsr_dps;     // Always 2000
    uint8_t  accel_fsr_g;      // Always 16

    // AAF Configuration (register values)
    uint8_t  gyro_aaf_delt;
    uint8_t  gyro_aaf_bitshift;
    uint16_t gyro_aaf_deltsqr;
    uint8_t  accel_aaf_delt;
    uint8_t  accel_aaf_bitshift;
    uint16_t accel_aaf_deltsqr;

    // UI Filter Configuration
    uint8_t  ui_bw_code_gyro;   // 0-15 (15 = wide/low-latency)
    uint8_t  ui_bw_code_accel;  // 0-15
    uint8_t  ui_order_gyro;     // 1 or 2
    uint8_t  ui_order_accel;    // 1 or 2
};

/**
 * @brief Preset lookup table (imu_hal.md specification)
 *
 * Four intent-based presets provide validated filter/ODR combinations.
 * Reference: imu_hal.md lines 42-58 (preset table + AAF register values)
 *
 * All presets use AAF 258Hz (Betaflight default) with UI filter code 15 (low-latency).
 * AAF register values from datasheet Table 15 - DELT, DELTSQR, and BITSHIFT must match.
 */
static const ICM42688PresetConfig ICM42688_PRESETS[] = {
    // SAFE: 1kHz ODR, AAF 258/170Hz, UI code 15 (low-latency), 1st-order
    // Gyro AAF 258Hz: delt=6, deltsqr=36, bitshift=10 (datasheet Table 15)
    // Accel AAF 170Hz: delt=4, deltsqr=16, bitshift=11
    {1000, 1000, 2000, 16,  6,10,0x0024,  4,11,0x0010,  15,15, 1,1},

    // SMOOTH: 4kHz ODR, AAF 258/170Hz, UI code 15 (low-latency), 1st-order
    // Gyro AAF 258Hz: delt=6, deltsqr=36, bitshift=10 (datasheet Table 15)
    // Accel AAF 170Hz: delt=4, deltsqr=16, bitshift=11
    {4000, 1000, 2000, 16,  6,10,0x0024,  4,11,0x0010,  15,15, 1,1},

    // BALANCED: gyro 2kHz, accel 200Hz, AAF 258/170Hz, UI code 15, 1st-order
    // The rates the flown dRehmFlight tunes were made at (Air75, Pavo Pico II):
    // the same register values (GYRO_ODR 0x05, ACCEL_ODR 0x07) as before the
    // ODR codes were corrected, when this entry asked for 4kHz/1kHz. Changing
    // them changes flight behaviour and calls for re-tuning.
    // Gyro AAF 258Hz: delt=6, deltsqr=36, bitshift=10 (datasheet Table 15)
    // Accel AAF 170Hz: delt=4, deltsqr=16, bitshift=11
    {2000, 200, 2000, 16,  6,10,0x0024,  4,11,0x0010,  15,15, 1,1},

    // ACRO: 8kHz ODR, AAF 303/170Hz, UI code 15, 1st-order
    // Gyro AAF 303Hz: delt=7, deltsqr=49, bitshift=10 (datasheet Table 15)
    // Accel AAF 170Hz: delt=4, deltsqr=16, bitshift=11
    {8000, 1000, 2000, 16,  7,10,0x0031,  4,11,0x0010,  15,15, 1,1}
};

// Helper function: Select register bank
void ICM42688::setUserBank(uint8_t bank) {
    bank &= 7;
    if (bank != currentBank_) {
        bus_->writeReg(ICM426XX_RA_REG_BANK_SEL, bank);
        currentBank_ = bank;
    }
}

// Get human-readable chip name
const char* ICM42688::typeName() const {
    switch (whoAmI_) {
    case ICM_42605_SPI:
        return "ICM42605";
    case ICM_42688P_SPI:
        return "ICM42688P";
    case IIM_42653_SPI:
        return "IIM42653";
    }
    return "UNKNOWN";
}

// Factory method: Detect and initialize IMU
ICM42688* ICM42688::detect(DeviceBus* bus) {
    // Runs at the caller's detection clock; init raises it once the chip is known
    uint8_t attemptsRemaining = 20;
    do {
        const uint8_t whoAmI = bus->readReg(MPU_RA_WHO_AM_I);
        switch (whoAmI) {
        case ICM42605_WHO_AM_I_CONST:
        case ICM42688P_WHO_AM_I_CONST:
        case IIM42653_WHO_AM_I_CONST: {
            auto icm = new ICM42688(bus, whoAmI);
            return icm;
        }
        }
        delay(1);
    } while (attemptsRemaining--);

    return nullptr;
}

// Protected constructor: Performs full initialization
ICM42688::ICM42688(DeviceBus* bus, uint8_t whoAmI)
    : bus_(bus) {

    whoAmI_ = whoAmI;

    // Set scale factors based on chip type
    switch (whoAmI_) {
      case ICM_42605_SPI:
      case ICM_42688P_SPI:
        accScale_ = 16.0f / 32768.0f;   // ±16g (2048 LSB/g)
        gyrScale_ = 2000.0f / 32768.0f; // ±2000 DPS
        break;
      case IIM_42653_SPI:
        accScale_ = 32.0f / 32768.0f;   // ±32g (1024 LSB/g)
        gyrScale_ = 4000.0f / 32768.0f; // ±4000 DPS
        break;
    }

    bus_->setFreq(ICM426XX_MAX_SPI_CLK_HZ);

    // Turn off ACC and GYRO for configuration
    // See section 12.9 in ICM-42688-P datasheet v1.7
    setUserBank(ICM426XX_BANK_SELECT0);
    bus_->writeReg(ICM426XX_RA_PWR_MGMT0, ICM426XX_PWR_MGMT0_GYRO_ACCEL_MODE_OFF);

    // Select Anti-Alias Filter configuration
    aafConfig_t aafConfig;
    switch (whoAmI_) {
    case ICM_42605_SPI:
        aafConfig = aafLUT42605[AAF_CONFIG_258HZ];
        break;
    case ICM_42688P_SPI:
    case IIM_42653_SPI:
    default:
        aafConfig = aafLUT42688[AAF_CONFIG_258HZ];
    }

    // Configure gyro Anti-Alias Filter (section 5.3 "ANTI-ALIAS FILTER")
    setUserBank(ICM426XX_BANK_SELECT1);
    bus_->writeReg(ICM426XX_RA_GYRO_CONFIG_STATIC3, aafConfig.delt);
    bus_->writeReg(ICM426XX_RA_GYRO_CONFIG_STATIC4, aafConfig.deltSqr & 0xFF);
    bus_->writeReg(ICM426XX_RA_GYRO_CONFIG_STATIC5, (aafConfig.deltSqr >> 8) | (aafConfig.bitshift << 4));

    // Configure accel Anti-Alias Filter
    setUserBank(ICM426XX_BANK_SELECT2);
    bus_->writeReg(ICM426XX_RA_ACCEL_CONFIG_STATIC2, aafConfig.delt << 1);
    bus_->writeReg(ICM426XX_RA_ACCEL_CONFIG_STATIC3, aafConfig.deltSqr & 0xFF);
    bus_->writeReg(ICM426XX_RA_ACCEL_CONFIG_STATIC4, (aafConfig.deltSqr >> 8) | (aafConfig.bitshift << 4));

    // Configure gyro and accel UI Filters
    setUserBank(ICM426XX_BANK_SELECT0);
    bus_->writeReg(ICM426XX_RA_GYRO_ACCEL_CONFIG0, ICM426XX_ACCEL_UI_FILT_BW_LOW_LATENCY | ICM426XX_GYRO_UI_FILT_BW_LOW_LATENCY);

    // Configure interrupt pin characteristics (but don't enable DRDY yet)
    // INT1: push-pull, active-high, pulsed output
    bus_->writeReg(ICM426XX_RA_INT_CONFIG, ICM426XX_INT1_MODE_PULSED | ICM426XX_INT1_DRIVE_CIRCUIT_PP | ICM426XX_INT1_POLARITY_ACTIVE_HIGH);
    bus_->writeReg(ICM426XX_RA_INT_CONFIG0, ICM426XX_UI_DRDY_INT_CLEAR_ON_SBR);
    // Note: INT_SOURCE0 NOT written here - DRDY disabled by default
    // Call enableDataReadyInt() to enable interrupt

    uint8_t intConfig1Value = bus_->readReg(ICM426XX_RA_INT_CONFIG1);
    // Datasheet: "User should change setting to 0 from default setting of 1"
    intConfig1Value &= ~(1 << ICM426XX_INT_ASYNC_RESET_BIT);
    intConfig1Value |= (ICM426XX_INT_TPULSE_DURATION_8 | ICM426XX_INT_TDEASSERT_DISABLED);
    bus_->writeReg(ICM426XX_RA_INT_CONFIG1, intConfig1Value);

    // Disable AFSR to prevent stalls in gyro output
    uint8_t intfConfig1Value = bus_->readReg(ICM426XX_INTF_CONFIG1);
    intfConfig1Value &= ~ICM426XX_INTF_CONFIG1_AFSR_MASK;
    intfConfig1Value |= ICM426XX_INTF_CONFIG1_AFSR_DISABLE;
    bus_->writeReg(ICM426XX_INTF_CONFIG1, intfConfig1Value);

    // Turn on gyro and accel to configure ODR and FSR
    bus_->writeReg(ICM426XX_RA_PWR_MGMT0, ICM426XX_PWR_MGMT0_TEMP_DISABLE_OFF | ICM426XX_PWR_MGMT0_ACCEL_MODE_LN | ICM426XX_PWR_MGMT0_GYRO_MODE_LN);
    delay(1);

    // Set output data rate to 1kHz
    uint8_t odrConfig = odrLUT[ODR_CONFIG_1K];
    samplingRateHz_ = 1000;

    // Set gyro/accel to maximum FSR for chip
    // ICM42605, ICM_42688P: 2000DPS and 16G
    // IIM42653: 4000DPS and 32G
    bus_->writeReg(ICM426XX_RA_GYRO_CONFIG0, (0 << 5) | (odrConfig & 0x0F));
    delay(15);
    bus_->writeReg(ICM426XX_RA_ACCEL_CONFIG0, (0 << 5) | (odrConfig & 0x0F));
    delay(15);

    // Select little-endian data mode
    bus_->writeReg(ICM426XX_RA_INTF_CONFIG0, ICM426XX_INTF_CONFIG0_LITTLE_ENDIAN);
}

// Read 6-axis gyro/accel data
void ICM42688::read(int16_t* accgyr) {
    // Ensure we're on Bank 0 where data registers live
    setUserBank(ICM426XX_BANK_SELECT0);
    // Read 12 bytes: ax,ay,az,gx,gy,gz (little endian)
    bus_->readRegs(ICM426XX_RA_ACCEL_DATA_X1, (uint8_t*)accgyr, 12);
}

// =============================================================================
// Preset-Based Configuration Implementation
// =============================================================================

/**
 * @brief Apply intent-based preset configuration
 *
 * Configures ODR, FSR, AAF, and UI filters per imu_hal.md specification.
 * All presets use ±2000dps/±16g FSR per imu_hal.md lines 20-21.
 *
 * @return true if configuration verified successfully, false if verification failed
 */
bool ICM42688::applyPreset(ImuPreset preset) {
    const ICM42688PresetConfig& cfg = ICM42688_PRESETS[static_cast<uint8_t>(preset)];

    // 1. Turn OFF gyro and accel before configuration changes
    // CRITICAL: Per ICM-42688-P datasheet section 12.9, sensors must be OFF
    // when modifying filter configuration registers (AAF, UI filters)
    // This matches Betaflight's initialization sequence
    setUserBank(ICM426XX_BANK_SELECT0);
    bus_->writeReg(ICM426XX_RA_PWR_MGMT0, ICM426XX_PWR_MGMT0_GYRO_ACCEL_MODE_OFF);
    delay(1);  // Allow power-down to complete

    // 2. Configure AAF filters (bank switching required) - do this FIRST while sensors off
    AAFConfig gyro_aaf = {cfg.gyro_aaf_delt, cfg.gyro_aaf_deltsqr, cfg.gyro_aaf_bitshift};
    AAFConfig accel_aaf = {cfg.accel_aaf_delt, cfg.accel_aaf_deltsqr, cfg.accel_aaf_bitshift};
    setGyroAAF(gyro_aaf);
    setAccelAAF(accel_aaf);

    // 3. Configure UI filters (Bank 0) - while sensors off
    setUIFilters(cfg.ui_bw_code_gyro, cfg.ui_bw_code_accel,
                 cfg.ui_order_gyro, cfg.ui_order_accel);

    // 4. Ensure AFSR is disabled (prevents gyro stalls per ArduPilot PR #25332)
    disableAFSR();

    // 5. Turn sensors back ON in Low Noise mode
    setUserBank(ICM426XX_BANK_SELECT0);
    bus_->writeReg(ICM426XX_RA_PWR_MGMT0,
                   ICM426XX_PWR_MGMT0_TEMP_DISABLE_OFF |
                   ICM426XX_PWR_MGMT0_ACCEL_MODE_LN |
                   ICM426XX_PWR_MGMT0_GYRO_MODE_LN);
    delay(1);  // Per Betaflight: 1ms after power-on before ODR/FSR config

    // 6. Set ODR and FSR (sensors must be ON for these registers)
    setGyroODR(cfg.gyro_odr_hz);
    setAccelODR(cfg.accel_odr_hz);
    setGyroFSR_internal(cfg.gyro_fsr_dps);
    setAccelFSR_internal(cfg.accel_fsr_g);

    // 7. Wait for gyro startup (datasheet: 45ms typical)
    delay(50);

    // Store effective sampling rate
    samplingRateHz_ = cfg.gyro_odr_hz;

    // 8. Verify critical registers were written correctly
    return verifyConfiguration(preset);
}

/**
 * @brief Verify current register configuration matches expected preset
 *
 * Reads back critical registers and compares to expected values.
 * Verifies FSR, ODR, AFSR disable, and AAF enable bits.
 *
 * @param preset Expected preset configuration
 * @return true if all critical registers match expected values
 */
bool ICM42688::verifyConfiguration(ImuPreset preset) const {
    const ICM42688PresetConfig& cfg = ICM42688_PRESETS[static_cast<uint8_t>(preset)];

    // Cast away const for bank switching (read-only operation, but needs bank select)
    ICM42688* self = const_cast<ICM42688*>(this);

    // Expected ODR codes
    const uint8_t expected_gyro_odr = odrCode(cfg.gyro_odr_hz);
    const uint8_t expected_accel_odr = odrCode(cfg.accel_odr_hz);
    if (expected_gyro_odr == 0 || expected_accel_odr == 0) {
        return false;
    }

    // Expected FSR codes (always 0 for ±2000dps/±16g)
    uint8_t expected_gyro_fsr = 0;  // ±2000 dps
    uint8_t expected_accel_fsr = 0; // ±16g

    // 1. Verify GYRO_CONFIG0 (Bank 0): FSR[7:5] + ODR[3:0]
    self->setUserBank(ICM426XX_BANK_SELECT0);
    uint8_t gyro_config0 = bus_->readReg(ICM426XX_RA_GYRO_CONFIG0);
    uint8_t actual_gyro_fsr = (gyro_config0 >> 5) & 0x07;
    uint8_t actual_gyro_odr = gyro_config0 & 0x0F;
    if (actual_gyro_fsr != expected_gyro_fsr || actual_gyro_odr != expected_gyro_odr) {
        return false;
    }

    // 2. Verify ACCEL_CONFIG0 (Bank 0): FSR[7:5] + ODR[3:0]
    uint8_t accel_config0 = bus_->readReg(ICM426XX_RA_ACCEL_CONFIG0);
    uint8_t actual_accel_fsr = (accel_config0 >> 5) & 0x07;
    uint8_t actual_accel_odr = accel_config0 & 0x0F;
    if (actual_accel_fsr != expected_accel_fsr || actual_accel_odr != expected_accel_odr) {
        return false;
    }

    // 3. Verify INTF_CONFIG1 (Bank 0): AFSR disable bit[6] should be set
    uint8_t intf_config1 = bus_->readReg(ICM426XX_INTF_CONFIG1);
    if ((intf_config1 & ICM426XX_INTF_CONFIG1_AFSR_DISABLE) != ICM426XX_INTF_CONFIG1_AFSR_DISABLE) {
        return false;
    }

    // 4. Verify Gyro AAF enable (Bank 1, reg 0x0B, bit 0)
    self->setUserBank(ICM426XX_BANK_SELECT1);
    uint8_t gyro_aaf_enable = bus_->readReg(0x0B);
    if ((gyro_aaf_enable & 0x01) != 0x01) {
        return false;
    }

    // 5. Verify Accel AAF enable (Bank 2, reg 0x03, bit 0)
    self->setUserBank(ICM426XX_BANK_SELECT2);
    uint8_t accel_aaf_enable = bus_->readReg(0x03);
    if ((accel_aaf_enable & 0x01) != 0x01) {
        return false;
    }

    // Restore to Bank 0
    self->setUserBank(ICM426XX_BANK_SELECT0);

    return true;
}

// =============================================================================
// Protected Low-Level Configuration Methods
// =============================================================================

/**
 * @brief Set gyro output data rate (ODR)
 * @param odr_hz ODR in Hz (8000, 4000, 2000, 1000 or 200)
 *
 * ODR codes (datasheet DS-000347 section 5.6):
 *   8kHz = 0x03, 4kHz = 0x04, 2kHz = 0x05, 1kHz = 0x06, 200Hz = 0x07
 */
void ICM42688::setGyroODR(uint16_t odr_hz) {
    const uint8_t odr_code = odrCode(odr_hz);
    if (odr_code == 0) {
        return;  // Invalid ODR
    }

    // Read-modify-write GYRO_CONFIG0 (preserve FSR bits[5:3])
    setUserBank(ICM426XX_BANK_SELECT0);
    uint8_t reg_val = bus_->readReg(ICM426XX_RA_GYRO_CONFIG0);
    reg_val = (reg_val & 0xF0) | (odr_code & 0x0F);
    bus_->writeReg(ICM426XX_RA_GYRO_CONFIG0, reg_val);
}

/**
 * @brief Set accel output data rate (ODR)
 * @param odr_hz ODR in Hz (8000, 4000, 2000, 1000 or 200)
 */
void ICM42688::setAccelODR(uint16_t odr_hz) {
    const uint8_t odr_code = odrCode(odr_hz);
    if (odr_code == 0) {
        return;  // Invalid ODR
    }

    // Read-modify-write ACCEL_CONFIG0 (preserve FSR bits[5:3])
    setUserBank(ICM426XX_BANK_SELECT0);
    uint8_t reg_val = bus_->readReg(ICM426XX_RA_ACCEL_CONFIG0);
    reg_val = (reg_val & 0xF0) | (odr_code & 0x0F);
    bus_->writeReg(ICM426XX_RA_ACCEL_CONFIG0, reg_val);
}

/**
 * @brief Set gyro full-scale range (FSR) - internal method
 * @param fsr_dps FSR in dps (250, 500, 1000, or 2000)
 */
void ICM42688::setGyroFSR_internal(uint16_t fsr_dps) {
    uint8_t fsr_code;
    float scale;
    switch(fsr_dps) {
        case 2000: fsr_code = 0; scale = 2000.0f / 32768.0f; break;  // ±2000 dps
        case 1000: fsr_code = 1; scale = 1000.0f / 32768.0f; break;  // ±1000 dps
        case 500:  fsr_code = 2; scale = 500.0f / 32768.0f; break;   // ±500 dps
        case 250:  fsr_code = 3; scale = 250.0f / 32768.0f; break;   // ±250 dps
        default: return;  // Invalid FSR
    }

    // Read-modify-write GYRO_CONFIG0 (preserve ODR bits[3:0])
    setUserBank(ICM426XX_BANK_SELECT0);
    uint8_t reg_val = bus_->readReg(ICM426XX_RA_GYRO_CONFIG0);
    reg_val = (reg_val & 0x0F) | (fsr_code << 5);
    bus_->writeReg(ICM426XX_RA_GYRO_CONFIG0, reg_val);

    // Update scale factor for read() method
    gyrScale_ = scale;
}

/**
 * @brief Set accel full-scale range (FSR) - internal method
 * @param fsr_g FSR in g (2, 4, 8, or 16)
 */
void ICM42688::setAccelFSR_internal(uint16_t fsr_g) {
    uint8_t fsr_code;
    float scale;
    switch(fsr_g) {
        case 16: fsr_code = 0; scale = 16.0f / 32768.0f; break;   // ±16g
        case 8:  fsr_code = 1; scale = 8.0f / 32768.0f; break;    // ±8g
        case 4:  fsr_code = 2; scale = 4.0f / 32768.0f; break;    // ±4g
        case 2:  fsr_code = 3; scale = 2.0f / 32768.0f; break;    // ±2g
        default: return;  // Invalid FSR
    }

    // Read-modify-write ACCEL_CONFIG0 (preserve ODR bits[3:0])
    setUserBank(ICM426XX_BANK_SELECT0);
    uint8_t reg_val = bus_->readReg(ICM426XX_RA_ACCEL_CONFIG0);
    reg_val = (reg_val & 0x0F) | (fsr_code << 5);
    bus_->writeReg(ICM426XX_RA_ACCEL_CONFIG0, reg_val);

    // Update scale factor for read() method
    accScale_ = scale;
}

/**
 * @brief Configure gyro anti-alias filter (AAF)
 * @param config AAF configuration (delt, deltsqr, bitshift)
 *
 * Register locations per imu_hal.md lines 64-65 (Bank 1):
 *   0x0B: enable
 *   0x0C: DELT
 *   0x0D: DELTSQR[7:0]
 *   0x0E: BITSHIFT[7:4] + DELTSQR[11:8]
 */
void ICM42688::setGyroAAF(const AAFConfig& config) {
    setUserBank(ICM426XX_BANK_SELECT1);  // Switch to Bank 1
    bus_->writeReg(0x0B, 0x01);  // Enable AAF
    bus_->writeReg(0x0C, config.delt);
    bus_->writeReg(0x0D, config.deltsqr & 0xFF);  // DELTSQR[7:0]
    bus_->writeReg(0x0E, (config.bitshift << 4) | ((config.deltsqr >> 8) & 0x0F));  // BITSHIFT + DELTSQR[11:8]
    setUserBank(ICM426XX_BANK_SELECT0);  // Return to Bank 0
}

/**
 * @brief Configure accel anti-alias filter (AAF)
 * @param config AAF configuration (delt, deltsqr, bitshift)
 *
 * Register locations per imu_hal.md lines 66-67 (Bank 2):
 *   0x03: DELT bits[6:1] + enable bit[0]
 *   0x04: DELTSQR[7:0]
 *   0x05: BITSHIFT[7:4] + DELTSQR[11:8]
 */
void ICM42688::setAccelAAF(const AAFConfig& config) {
    setUserBank(ICM426XX_BANK_SELECT2);  // Switch to Bank 2
    bus_->writeReg(0x03, (config.delt << 1) | 0x01);  // DELT[6:1] + enable bit[0]
    bus_->writeReg(0x04, config.deltsqr & 0xFF);  // DELTSQR[7:0]
    bus_->writeReg(0x05, (config.bitshift << 4) | ((config.deltsqr >> 8) & 0x0F));  // BITSHIFT + DELTSQR[11:8]
    setUserBank(ICM426XX_BANK_SELECT0);  // Return to Bank 0
}

/**
 * @brief Configure UI (User Interface) filters
 * @param gyro_bw Gyro UI filter bandwidth code (0-15, 15=wide/low-latency)
 * @param accel_bw Accel UI filter bandwidth code (0-15)
 * @param gyro_order Gyro filter order (1=1st-order, 2=2nd-order)
 * @param accel_order Accel filter order (1=1st-order, 2=2nd-order)
 *
 * Register locations per ICM-42688-P datasheet (Bank 0):
 *   0x52: GYRO_ACCEL_CONFIG0 - gyro BW[3:0], accel BW[7:4]
 *   0x51: GYRO_CONFIG1 - gyro order bits[3:2] (0=1st, 1=2nd, 2=3rd)
 *   0x53: ACCEL_CONFIG1 - accel order bits[4:3] (0=1st, 1=2nd, 2=3rd)
 */
void ICM42688::setUIFilters(uint8_t gyro_bw, uint8_t accel_bw, uint8_t gyro_order, uint8_t accel_order) {
    setUserBank(ICM426XX_BANK_SELECT0);

    // GYRO_ACCEL_CONFIG0 (0x52): gyro BW[3:0], accel BW[7:4]
    bus_->writeReg(0x52, (accel_bw << 4) | gyro_bw);

    // GYRO_CONFIG1 (0x51): gyro order bits[3:2] (0=1st-order, 1=2nd-order, 2=3rd-order)
    uint8_t gyro_order_code = (gyro_order == 1) ? 0 : 1;  // 1st-order=0, 2nd-order=1
    uint8_t reg_val = bus_->readReg(0x51);
    reg_val = (reg_val & ~0x0C) | (gyro_order_code << 2);
    bus_->writeReg(0x51, reg_val);

    // ACCEL_CONFIG1 (0x53): accel order bits[4:3] (0=1st-order, 1=2nd-order, 2=3rd-order)
    uint8_t accel_order_code = (accel_order == 1) ? 0 : 1;  // 1st-order=0, 2nd-order=1
    reg_val = bus_->readReg(0x53);
    reg_val = (reg_val & ~0x18) | (accel_order_code << 3);
    bus_->writeReg(0x53, reg_val);
}

/**
 * @brief Disable Auto-FSR (AFSR) workaround
 *
 * Fix for stalls in gyro output per ArduPilot PR #25332.
 * AFSR causes sticky samples during internal range switching.
 */
void ICM42688::disableAFSR() {
    setUserBank(ICM426XX_BANK_SELECT0);
    uint8_t intfConfig1 = bus_->readReg(ICM426XX_INTF_CONFIG1);
    intfConfig1 &= ~ICM426XX_INTF_CONFIG1_AFSR_MASK;
    intfConfig1 |= ICM426XX_INTF_CONFIG1_AFSR_DISABLE;
    bus_->writeReg(ICM426XX_INTF_CONFIG1, intfConfig1);
}

// =============================================================================
// Interrupt Configuration
// =============================================================================

/**
 * @brief Enable data ready interrupt on INT pin
 *
 * INT_SOURCE0 register bit 3 enables UI data ready interrupt routing to INT1.
 * Pin characteristics (push-pull, active-high, pulsed) configured in constructor.
 */
void ICM42688::enableDataReadyInt() {
    setUserBank(ICM426XX_BANK_SELECT0);
    bus_->writeReg(ICM426XX_RA_INT_SOURCE0, ICM426XX_UI_DRDY_INT1_EN_ENABLED);
}

/**
 * @brief Disable data ready interrupt on INT pin
 *
 * Clears INT_SOURCE0 to disable all interrupt sources on INT1.
 */
void ICM42688::disableDataReadyInt() {
    setUserBank(ICM426XX_BANK_SELECT0);
    bus_->writeReg(ICM426XX_RA_INT_SOURCE0, 0x00);
}

// =============================================================================
// DeviceBase Tier 2/3 Extended API Implementation
// =============================================================================

/**
 * @brief Set gyroscope FSR (DeviceBase interface)
 */
bool ICM42688::setGyroFSR(GyroFSR fsr) {
    uint16_t fsr_dps;
    switch(fsr) {
        case GyroFSR::DPS_250:  fsr_dps = 250;  break;
        case GyroFSR::DPS_500:  fsr_dps = 500;  break;
        case GyroFSR::DPS_1000: fsr_dps = 1000; break;
        case GyroFSR::DPS_2000: fsr_dps = 2000; break;
        default: return false;
    }
    setGyroFSR_internal(fsr_dps);
    return true;
}

/**
 * @brief Set accelerometer FSR (DeviceBase interface)
 */
bool ICM42688::setAccelFSR(AccelFSR fsr) {
    uint16_t fsr_g;
    switch(fsr) {
        case AccelFSR::G_2:  fsr_g = 2;  break;
        case AccelFSR::G_4:  fsr_g = 4;  break;
        case AccelFSR::G_8:  fsr_g = 8;  break;
        case AccelFSR::G_16: fsr_g = 16; break;
        default: return false;
    }
    setAccelFSR_internal(fsr_g);
    return true;
}

/**
 * @brief Read register directly (Bank 0 only)
 * @note For multi-bank access, use setUserBank() first (internal method)
 */
uint8_t ICM42688::readReg(uint8_t reg) {
    setUserBank(ICM426XX_BANK_SELECT0);
    return bus_->readReg(reg);
}

/**
 * @brief Write register directly (Bank 0 only)
 */
bool ICM42688::writeReg(uint8_t reg, uint8_t value) {
    setUserBank(ICM426XX_BANK_SELECT0);
    bus_->writeReg(reg, value);
    return true;
}

/**
 * @brief Write register and verify (Bank 0 only)
 */
bool ICM42688::writeRegVerify(uint8_t reg, uint8_t value) {
    setUserBank(ICM426XX_BANK_SELECT0);
    bus_->writeReg(reg, value);
    uint8_t readback = bus_->readReg(reg);
    return (readback == value);
}
