#include "IMU.h"

#include "arduino/imu_dev.h"

// ============================================================================
// IMU Class Implementation
// ============================================================================

IMU::IMU() = default;

// Betaflight detects every gyro at 1 MHz (accgyro_mpu.c MPU_MAX_SPI_DETECT_CLK_HZ)
static constexpr uint32_t IMU_DETECT_FREQ_HZ = 1000000;

IMU::Result IMU::Init(SPIClass& spi, Pin cs_pin, uint32_t spi_freq_hz)
{
    (void)spi_freq_hz;
    return Init(spi, cs_pin, IMU_DETECT_FREQ_HZ, 0);
}

IMU::Result IMU::Init(SPIClass& spi, Pin cs_pin, uint32_t setup_freq_hz, uint32_t max_freq_hz)
{
    initialized_ = false;
    if (setup_freq_hz != 0 && setup_freq_hz != IMU_DETECT_FREQ_HZ) {
        return Result::ERR;
    }

    const int dev = imuDevOpen(dev_, spi.getInstance(), spi.getMosi(), spi.getMiso(),
                               spi.getSclk(), cs_pin.toPinName(), max_freq_hz,
                               static_cast<uint8_t>(Preset::BALANCED));
    if (dev < 0) {
        return Result::ERR;
    }
    dev_ = dev;
    initialized_ = true;

    // Init() applied BALANCED
    const Result result = ApplyPresetRecord(Preset::BALANCED, false);
    return result;
}

IMU::Result IMU::ApplyPreset(Preset preset)
{
    if (!initialized_) {
        return Result::ERR;
    }
    return ApplyPresetRecord(preset, true);
}

IMU::Result IMU::ApplyPresetRecord(Preset preset, bool write)
{
    uint16_t gyro_hz = 0;
    uint16_t accel_hz = 0;
    if (write) {
        if (!imuDevApplyPreset(dev_, static_cast<uint8_t>(preset), &gyro_hz, &accel_hz)) {
            return Result::ERR;
        }
    } else if (!imuDevPresetRates(dev_, static_cast<uint8_t>(preset), &gyro_hz, &accel_hz)) {
        return Result::ERR;
    }

    // Every preset sets ±2000dps/±16g
    gyro_sensitivity_ = ICM42688P_GYRO_SENS_2000;
    accel_sensitivity_ = ICM42688P_ACCEL_SENS_16G;
    gyro_odr_hz_ = gyro_hz;
    accel_odr_hz_ = accel_hz;
    return Result::OK;
}

IMU::ChipType IMU::GetChipType()
{
    if (!initialized_) {
        return ChipType::UNKNOWN;
    }
    switch (imuDevWhoAmI(dev_)) {
        case 0x12: return ChipType::ICM20602;
        case 0x24: return ChipType::BMI270;
        case 0x47: return ChipType::ICM42688_P;
        case 0x68: return ChipType::MPU_6000;
        case 0x71: return ChipType::MPU_9250;
        case 0x98: return ChipType::ICM20689;
        case 0xAC: return ChipType::ICM20601;
        default:   return ChipType::UNKNOWN;
    }
}

uint8_t IMU::GetWhoAmI() const
{
    return initialized_ ? imuDevWhoAmI(dev_) : 0;
}

const char* IMU::GetChipName() const
{
    return initialized_ ? imuDevName(dev_) : "none";
}

int IMU::EnableDataReadyInt()
{
    if (!initialized_) return -1;
    imuDevSetDataReadyInt(dev_, true);
    return 0;
}

int IMU::DisableDataReadyInt()
{
    if (!initialized_) return -1;
    imuDevSetDataReadyInt(dev_, false);
    return 0;
}

// ============================================================================
// Tier 2 Extended API: FSR Configuration
// ============================================================================

IMU::Result IMU::SetGyroFSR_Ex(GyroFSR fsr)
{
    if (!initialized_) return Result::ERR;
    if (!imuDevSetGyroFsr(dev_, static_cast<uint8_t>(fsr))) {
        return Result::ERR;
    }
    switch (fsr) {
        case GyroFSR::DPS_250:  gyro_sensitivity_ = ICM42688P_GYRO_SENS_250;  break;
        case GyroFSR::DPS_500:  gyro_sensitivity_ = ICM42688P_GYRO_SENS_500;  break;
        case GyroFSR::DPS_1000: gyro_sensitivity_ = ICM42688P_GYRO_SENS_1000; break;
        case GyroFSR::DPS_2000: gyro_sensitivity_ = ICM42688P_GYRO_SENS_2000; break;
    }
    return Result::OK;
}

IMU::Result IMU::SetAccelFSR_Ex(AccelFSR fsr)
{
    if (!initialized_) return Result::ERR;
    if (!imuDevSetAccFsr(dev_, static_cast<uint8_t>(fsr))) {
        return Result::ERR;
    }
    switch (fsr) {
        case AccelFSR::G_2:  accel_sensitivity_ = ICM42688P_ACCEL_SENS_2G;  break;
        case AccelFSR::G_4:  accel_sensitivity_ = ICM42688P_ACCEL_SENS_4G;  break;
        case AccelFSR::G_8:  accel_sensitivity_ = ICM42688P_ACCEL_SENS_8G;  break;
        case AccelFSR::G_16: accel_sensitivity_ = ICM42688P_ACCEL_SENS_16G; break;
    }
    return Result::OK;
}

// ============================================================================
// Tier 3 Extended API: Direct Register Access
// ============================================================================

uint8_t IMU::ReadReg_Ex(uint8_t reg)
{
    return initialized_ ? imuDevReadReg(dev_, reg) : 0;
}

IMU::Result IMU::WriteReg_Ex(uint8_t reg, uint8_t value)
{
    if (!initialized_) return Result::ERR;
    imuDevWriteReg(dev_, reg, value);
    return Result::OK;
}

IMU::Result IMU::WriteRegVerify_Ex(uint8_t reg, uint8_t value)
{
    if (!initialized_) return Result::ERR;
    imuDevWriteReg(dev_, reg, value);
    delayMicroseconds(15);
    return imuDevReadReg(dev_, reg) == value ? Result::OK : Result::ERR;
}

int IMU::ReadIMU6(std::array<int16_t, 6>& buf)
{
    if (!initialized_) return -1;
    return imuDevRead(dev_, buf.data()) ? 0 : -1;
}

int IMU::getMotion6(int16_t* ax, int16_t* ay, int16_t* az,
                    int16_t* gx, int16_t* gy, int16_t* gz)
{
    std::array<int16_t, 6> imu_data;
    const int status = ReadIMU6(imu_data);
    if (status != 0) {
        return status;
    }
    *ax = imu_data[0];
    *ay = imu_data[1];
    *az = imu_data[2];
    *gx = imu_data[3];
    *gy = imu_data[4];
    *gz = imu_data[5];
    return 0;
}
