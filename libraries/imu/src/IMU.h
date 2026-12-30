#ifndef IMU_H
#define IMU_H

#include <cstdint>
#include <cstdio>
#include <array>
#include <SPI.h>
#include <Arduino.h>
#include <BF_Bus.h>

/**
 * @brief Gyroscope full-scale range (all supported chips)
 */
enum class GyroFSR : uint8_t {
    DPS_250  = 0,   ///< ±250 degrees/sec
    DPS_500  = 1,   ///< ±500 degrees/sec
    DPS_1000 = 2,   ///< ±1000 degrees/sec
    DPS_2000 = 3    ///< ±2000 degrees/sec
};

/**
 * @brief Accelerometer full-scale range (all supported chips)
 */
enum class AccelFSR : uint8_t {
    G_2  = 0,   ///< ±2g
    G_4  = 1,   ///< ±4g
    G_8  = 2,   ///< ±8g
    G_16 = 3    ///< ±16g
};

/*
 * ============================================================
 * Accelerometer Sensitivity (LSB per g)
 * ------------------------------------------------------------
 * The scale factor depends on the full-scale range (FSR),
 * which is configured in the ACCEL_CONFIG0 register.
 *
 *  |  Accel Range (g)  | Sensitivity (LSB/g)  |
 *  |-------------------|----------------------|
 *  |       ±16g        |         2048         |
 *  |        ±8g        |         4096         |
 *  |        ±4g        |         8192         |
 *  |        ±2g        |        16384         |
 *
 * ============================================================
 * Gyroscope Sensitivity (LSB per dps)
 * ------------------------------------------------------------
 * The scale factor depends on the full-scale range (FSR),
 * which is configured in the GYRO_CONFIG0 register.
 *
 *  |  Gyro Range (dps) | Sensitivity (LSB/dps) |
 *  |-------------------|-----------------------|
 *  |      ±2000        |         16.4          |
 *  |      ±1000        |         32.8          |
 *  |      ±500         |         65.5          |
 *  |      ±250         |        131.0          |
 *
 * ============================================================
 * Note:
 * - The raw sensor output is a signed 16-bit integer.
 * - To convert raw values to physical units:
 *      Accel (g)  = raw_value / sensitivity (LSB/g)
 *      Gyro (dps) = raw_value / sensitivity (LSB/dps)
 * - Make sure the FSR is correctly configured before using
 *   the sensitivity values in calculations.
 * ============================================================
 */

/**
 * @brief InvenSense IMU on Betaflight's gyro drivers (BF_Bus)
 *
 * Detects and sets up ICM-42605/42688-P, IIM-42653, MPU-6000, MPU-9250/9255
 * and ICM-20602/20608/20689 with Betaflight's drivers, reads them polled, and
 * applies the library's presets and full-scale ranges. The ICM-20601 is
 * detected but has no accelerometer driver, so Init() refuses it.
 */
class IMU
{
public:

    // Intent-based presets (imu_hal.md). Each chip's rates: ApplyPreset().
    enum class Preset : uint8_t
    {
        SAFE,      // Bring-up, very noisy frames (tight filtering)
        SMOOTH,    // Extra on-chip smoothing (moderate filtering)
        BALANCED,  // Default for a 2 kHz PID loop; applied by Init()
        ACRO       // Minimum phase lag (wide filtering)
    };

    enum class Result
    {
        OK,
        ERR,
    };

    enum class ChipType : uint8_t
    {
        UNKNOWN = 0x00,
        ICM20602 = 0x12,
        BMI270 = 0x24,      // CHIP_ID (0x00), not WHO_AM_I
        ICM42688_P = 0x47,
        MPU_6000 = 0x68,
        MPU_9250 = 0x71,
        ICM20689 = 0x98,
        ICM20601 = 0xAC,
    };

    // ========================================================================
    // Sensor Sensitivity Constants (LSB per physical unit)
    // ========================================================================

    // ICM-42688-P Accelerometer Sensitivity (LSB/g)
    static constexpr float ICM42688P_ACCEL_SENS_2G   = 16384.0f;
    static constexpr float ICM42688P_ACCEL_SENS_4G   = 8192.0f;
    static constexpr float ICM42688P_ACCEL_SENS_8G   = 4096.0f;
    static constexpr float ICM42688P_ACCEL_SENS_16G  = 2048.0f;

    // ICM-42688-P Gyroscope Sensitivity (LSB/(°/s))
    static constexpr float ICM42688P_GYRO_SENS_250   = 131.0f;
    static constexpr float ICM42688P_GYRO_SENS_500   = 65.5f;
    static constexpr float ICM42688P_GYRO_SENS_1000  = 32.8f;
    static constexpr float ICM42688P_GYRO_SENS_2000  = 16.4f;

    /**
     * @brief Construct an IMU object.
     */
    IMU();

    /**
     * @brief Detect and set up the IMU, then apply Preset::BALANCED.
     * @param spi The bus, constructed with its SPI instance and pins. Init()
     *        takes the instance and pins from it and drives the bus with
     *        BF_Bus: do not call spi.begin() for it.
     * @param cs_pin Chip select pin
     * @param setup_freq_hz Chip-detection clock: 0 or 1 MHz, the clock
     *        Betaflight detects at; any other value is refused
     * @param max_freq_hz Cap on the clock of every transfer after the chip's
     *        set-up (register access and sensor reads), for a board's wiring;
     *        0 = no cap. The set-up itself runs at the driver's clocks.
     * @return IMU::Result::OK on success, IMU::Result::ERR on failure.
     *
     * The drivers' clocks: ICM-426xx 24 MHz; MPU-6000/MPU-9250 1 MHz for
     * registers and 20 MHz for sensor data; ICM-206xx 8 MHz.
     */
    Result Init(SPIClass& spi, Pin cs_pin, uint32_t setup_freq_hz, uint32_t max_freq_hz);

    /**
     * @brief Initialize from a board's IMU config (e.g. BoardConfig::imu).
     * @param spi Reference to Arduino SPIClass instance
     * @param cfg IMU config: CS pin, setup clock and optional clock cap
     * @return IMU::Result::OK on success, IMU::Result::ERR on failure.
     */
    template <typename Config>
    Result Init(SPIClass& spi, const Config& cfg)
    {
        return Init(spi, cfg.spi.cs_pin, cfg.get_setup_freq(), cfg.max_freq_hz);
    }

    /**
     * @brief Initialize with a 1 MHz setup clock and no clock cap.
     * @param spi Reference to Arduino SPIClass instance
     * @param cs_pin Chip select pin number
     * @param spi_freq_hz Unused: the drivers set their own clocks. Use
     *        Init(spi, BoardConfig::imu) to apply a board's clock cap.
     * @return IMU::Result::OK on success, IMU::Result::ERR on failure.
     */
    Result Init(SPIClass& spi, Pin cs_pin, uint32_t spi_freq_hz);

    /**
     * @brief Apply intent-based preset configuration (recommended API)
     * @param preset Preset configuration (SAFE, SMOOTH, BALANCED, ACRO)
     * @return IMU::Result::OK on success, IMU::Result::ERR on failure.
     *
     * Configures ODR, FSR, AAF filters, and UI filters per imu_hal.md specification.
     * All presets use ±2000dps/±16g FSR. BALANCED is recommended default.
     * Output data rates (gyro/accel, Hz): ICM-426xx SAFE 1000/1000, SMOOTH
     * 4000/1000, BALANCED 4000/4000, ACRO 8000/1000; MPU-6000 1000/1000,
     * 1000/1000, 4000/1000, 8000/1000; ICM-206xx and MPU-9250 1000/1000,
     * 1000/1000, 8000/1000, 8000/1000.
     * BALANCED on the ICM-426xx resets the chip and runs Betaflight's set-up
     * at 4 kHz: registers written through WriteReg_Ex() are lost.
     */
    Result ApplyPreset(Preset preset);

    /**
     * @brief Get the accelerometer full-scale range.
     * @return Accel sensitivity value (updated upon change to FS value).
     */
    float GetAccelSensitivity() const { return accel_sensitivity_; }

    /**
     * @brief Get the gyroscope full-scale range.
     * @return Gyro sensitivity value (updated upon change to FS value).
     */
    float GetGyroSensitivity()  const { return gyro_sensitivity_; }

    /**
     * @brief Get the detected chip type via WHO_AM_I register.
     * @return ChipType enum value (UNKNOWN, ICM42688P, MPU6000, MPU9250).
     */
    ChipType GetChipType();

    /**
     * @brief Get the raw WHO_AM_I value read at Init().
     * @return WHO_AM_I register value, or 0 before a successful Init().
     *         Unlike GetChipType(), codes with no ChipType entry (e.g. 0x42
     *         ICM-42605) are returned as read.
     */
    uint8_t GetWhoAmI() const;

    /**
     * @brief Get the detected chip's name from its driver (e.g. "ICM42688P").
     * @return Chip name, or "none" before a successful Init().
     */
    const char* GetChipName() const;

    /**
     * @brief Enable the data ready interrupt on INT pin.
     * @return 0 on success, negative error code on failure.
     */
    int EnableDataReadyInt();

    /**
     * @brief Disable the data ready interrupt on INT pin.
     * @return 0 on success, negative error code on failure.
     */
    int DisableDataReadyInt();

    // ========================================================================
    // Tier 2 Extended API: FSR Configuration (works on all chips)
    // ========================================================================

    /**
     * @brief Set gyroscope full-scale range (Extended API)
     * @param fsr Full-scale range (DPS_250, DPS_500, DPS_1000, DPS_2000)
     * @return Result::OK on success, Result::ERR on failure
     *
     * Updates both the hardware register and sensitivity tracking.
     * Works on all supported IMU chips.
     */
    Result SetGyroFSR_Ex(GyroFSR fsr);

    /**
     * @brief Set accelerometer full-scale range (Extended API)
     * @param fsr Full-scale range (G_2, G_4, G_8, G_16)
     * @return Result::OK on success, Result::ERR on failure
     *
     * Updates both the hardware register and sensitivity tracking.
     * Works on all supported IMU chips.
     */
    Result SetAccelFSR_Ex(AccelFSR fsr);

    // ========================================================================
    // Tier 3 Extended API: Direct Register Access (power users)
    // ========================================================================

    /**
     * @brief Read register directly (Extended API)
     * @param reg Register address
     * @return Register value
     *
     * Raw access at the chip's register clock. On an ICM-426xx it reads the
     * user bank selected (REG_BANK_SEL 0x76, bank 0 after Init() and every
     * other call of this class); select another with WriteReg_Ex(0x76, bank)
     * and select bank 0 again after.
     */
    uint8_t ReadReg_Ex(uint8_t reg);

    /**
     * @brief Write register directly (Extended API)
     * @param reg Register address
     * @param value Value to write
     * @return Result::OK on success
     *
     * Raw access at the chip's register clock, on the ICM-426xx user bank
     * selected (see ReadReg_Ex()).
     */
    Result WriteReg_Ex(uint8_t reg, uint8_t value);

    /**
     * @brief Write register and verify (Extended API)
     * @param reg Register address
     * @param value Value to write
     * @return Result::OK if write verified, Result::ERR if verification failed
     */
    Result WriteRegVerify_Ex(uint8_t reg, uint8_t value);

    // No self-test: Betaflight, INAV, ArduPilot and PX4 skip it at startup.
    // Use WHO_AM_I and gyro bias calibration instead.

    /**
     * @brief Read accel and gyro data, polled (Betaflight's reads: accel, then gyro).
     * @param buf filled with Accel X Y Z followed by Gyro X Y Z
     * @return 0 on success, negative error code on failure.
     */
    int ReadIMU6(std::array<int16_t, 6>& buf);

    /**
     * @brief MPU6050/MPU9250 compatibility interface for reading IMU data.
     *        Wraps ReadIMU6() to provide familiar out-parameter interface.
     * @param ax, ay, az Accelerometer X, Y, Z output (raw int16_t)
     * @param gx, gy, gz Gyroscope X, Y, Z output (raw int16_t)
     * @return 0 on success, negative error code on failure.
     */
    int getMotion6(int16_t* ax, int16_t* ay, int16_t* az,
                   int16_t* gx, int16_t* gy, int16_t* gz);

    // No FIFO: read with ReadIMU6() or getMotion6().

private:
    // Write the preset (write) or only record what Init() applied, then
    // record its rates and sensitivities
    Result ApplyPresetRecord(Preset preset, bool write);

    int dev_ = -1;           // imu_dev handle
    bool initialized_ = false;

    float accel_sensitivity_{-1.0f};
    float gyro_sensitivity_{-1.0f};

    // Output data rates the last preset set
    uint16_t gyro_odr_hz_{0};
    uint16_t accel_odr_hz_{0};
};

#endif // IMU_H
