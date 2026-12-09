#include "IMU.h"
#include "stm32yyxx_ll_system.h"  // For DWT cycle counter

// ============================================================================
// IMU Class Implementation
// ============================================================================

IMU::IMU()
{
    // Initialize DWT ticks per microsecond
    us_ticks_ = SystemCoreClock / 1000000;
}

// Time from power-up before the IMU's SPI bus is accessed (from Betaflight)
static constexpr uint32_t IMU_SPI_STARTUP_MS = 100;

// Detection clock when the caller gives none
static constexpr uint32_t IMU_DEFAULT_SETUP_FREQ_HZ = 1000000;

IMU::Result IMU::Init(SPIClass& spi, Pin cs_pin, uint32_t spi_freq_hz)
{
    (void)spi_freq_hz;
    return Init(spi, cs_pin, IMU_DEFAULT_SETUP_FREQ_HZ, 0);
}

IMU::Result IMU::Init(SPIClass& spi, Pin cs_pin, uint32_t setup_freq_hz, uint32_t max_freq_hz)
{
    // Store SPI reference and configuration
    p_spi_ = &spi;
    cs_pin_ = cs_pin;
    cs_pin_name_ = cs_pin.toPinName();

    // Initialize CS pin
    pinMode(cs_pin_, OUTPUT);
    digitalWrite(cs_pin_, HIGH);

    // Initialize SPI
    p_spi_->begin();

    // Create DeviceBus for driver
    device_bus_ = new DeviceBusSPI(&spi, cs_pin);
    if (!device_bus_) {
        return Result::ERR;
    }
    device_bus_->setMaxFreq(max_freq_hz);

    // Detect at a clock every supported chip accepts; the detected driver
    // then sets its own clocks
    device_bus_->setFreq(setup_freq_hz ? setup_freq_hz : IMU_DEFAULT_SETUP_FREQ_HZ);

    while (millis() < IMU_SPI_STARTUP_MS) {
    }

    // Try detecting each supported IMU in order of preference
    // ICM42688 first (most capable), then MPU6000, MPU9250, ICM206xx

    // 1. Try ICM-42688-P (best filter options, newest chip)
    driver_ = ICM42688::detect(device_bus_);
    if (driver_) {
        // Apply default BALANCED preset (ICM-426xx: gyro 2 kHz, accel 200 Hz)
        driver_->applyPreset(ImuPreset::FILTER_BALANCED);
        gyro_odr_hz_ = 2000;
        accel_odr_hz_ = 200;
        goto detected;
    }

    // 2. Try MPU-6000 (classic, widely used)
    driver_ = MPU6000::detect(device_bus_);
    if (driver_) {
        driver_->applyPreset(ImuPreset::FILTER_BALANCED);
        gyro_odr_hz_ = 4000;
        accel_odr_hz_ = 1000;
        goto detected;
    }

    // 3. Try MPU-9250/9255 (9-axis, MPU6500-class)
    driver_ = MPU9250::detect(device_bus_);
    if (driver_) {
        driver_->applyPreset(ImuPreset::FILTER_BALANCED);
        gyro_odr_hz_ = 8000;  // MPU9250 BALANCED uses bypass mode
        accel_odr_hz_ = 8000;
        goto detected;
    }

    // 4. Try ICM-206xx family (ICM-20601, ICM-20602, ICM-20689)
    driver_ = ICM206xx::detect(device_bus_);
    if (driver_) {
        driver_->applyPreset(ImuPreset::FILTER_BALANCED);
        gyro_odr_hz_ = 8000;  // ICM206xx BALANCED uses bypass mode
        accel_odr_hz_ = 8000;
        goto detected;
    }

    // No IMU detected
    delete device_bus_;
    device_bus_ = nullptr;
    return Result::ERR;

detected:
    // Set default sensitivity values for ±2000dps/±16g (all presets use this)
    gyro_sensitivity_ = ICM42688P_GYRO_SENS_2000;
    accel_sensitivity_ = ICM42688P_ACCEL_SENS_16G;

    initialized_ = true;
    return Result::OK;
}

IMU::Result IMU::ApplyPreset(Preset preset)
{
    if (!initialized_ || !driver_) {
        return Result::ERR;
    }

    // Map IMU::Preset to ImuPreset (same order)
    ImuPreset driver_preset = static_cast<ImuPreset>(preset);

    // Apply preset and verify configuration (returns false if verification fails)
    if (!driver_->applyPreset(driver_preset)) {
        return Result::ERR;
    }

    // All presets use ±2000dps/±16g FSR
    gyro_sensitivity_ = ICM42688P_GYRO_SENS_2000;
    accel_sensitivity_ = ICM42688P_ACCEL_SENS_16G;

    // Update ODR tracking based on preset
    switch (preset) {
        case Preset::SAFE:
            gyro_odr_hz_ = 1000;
            accel_odr_hz_ = 1000;
            break;
        case Preset::SMOOTH:
        case Preset::BALANCED:
            gyro_odr_hz_ = 4000;
            accel_odr_hz_ = 1000;
            break;
        case Preset::ACRO:
            gyro_odr_hz_ = 8000;
            accel_odr_hz_ = 1000;
            break;
    }

    return Result::OK;
}

IMU::ChipType IMU::GetChipType()
{
    if (!initialized_ || !driver_) {
        return ChipType::UNKNOWN;
    }

    // driver stores WHO_AM_I in base class
    uint8_t who_am_i = driver_->whoAmI_;

    // Map WHO_AM_I value to ChipType enum
    switch (who_am_i) {
        case 0x12: return ChipType::ICM20602;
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
    if (!initialized_ || !driver_) {
        return 0;
    }
    return driver_->whoAmI_;
}

const char* IMU::GetChipName() const
{
    if (!initialized_ || !driver_) {
        return "none";
    }
    return driver_->typeName();
}

int IMU::EnableDataReadyInt()
{
    if (!initialized_ || !driver_) return -1;
    driver_->enableDataReadyInt();
    return 0;
}

int IMU::DisableDataReadyInt()
{
    if (!initialized_ || !driver_) return -1;
    driver_->disableDataReadyInt();
    return 0;
}

// ============================================================================
// Tier 2 Extended API: FSR Configuration
// ============================================================================

IMU::Result IMU::SetGyroFSR_Ex(GyroFSR fsr)
{
    if (!initialized_ || !driver_) return Result::ERR;

    if (!driver_->setGyroFSR(fsr)) {
        return Result::ERR;
    }

    // Update sensitivity tracking based on FSR
    switch(fsr) {
        case GyroFSR::DPS_250:  gyro_sensitivity_ = ICM42688P_GYRO_SENS_250;  break;
        case GyroFSR::DPS_500:  gyro_sensitivity_ = ICM42688P_GYRO_SENS_500;  break;
        case GyroFSR::DPS_1000: gyro_sensitivity_ = ICM42688P_GYRO_SENS_1000; break;
        case GyroFSR::DPS_2000: gyro_sensitivity_ = ICM42688P_GYRO_SENS_2000; break;
    }
    return Result::OK;
}

IMU::Result IMU::SetAccelFSR_Ex(AccelFSR fsr)
{
    if (!initialized_ || !driver_) return Result::ERR;

    if (!driver_->setAccelFSR(fsr)) {
        return Result::ERR;
    }

    // Update sensitivity tracking based on FSR
    switch(fsr) {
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
    if (!initialized_ || !driver_) return 0;
    return driver_->readReg(reg);
}

IMU::Result IMU::WriteReg_Ex(uint8_t reg, uint8_t value)
{
    if (!initialized_ || !driver_) return Result::ERR;
    return driver_->writeReg(reg, value) ? Result::OK : Result::ERR;
}

IMU::Result IMU::WriteRegVerify_Ex(uint8_t reg, uint8_t value)
{
    if (!initialized_ || !driver_) return Result::ERR;
    return driver_->writeRegVerify(reg, value) ? Result::OK : Result::ERR;
}

int IMU::ReadIMU6(std::array<int16_t, 6>& buf)
{
    if (!initialized_ || !driver_) return -1;

    // Use driver's read method
    driver_->read(buf.data());
    return 0;
}

int IMU::getMotion6(int16_t* ax, int16_t* ay, int16_t* az,
                     int16_t* gx, int16_t* gy, int16_t* gz)
{
    std::array<int16_t, 6> imu_data;
    int status = ReadIMU6(imu_data);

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

// ============================================================================
// Magnetometer API (MPU-9250/9255 only)
// ============================================================================

bool IMU::HasMagnetometer() const
{
    if (!initialized_ || !driver_) {
        return false;
    }
    return driver_->hasMagnetometer();
}

IMU::Result IMU::InitMagnetometer()
{
    if (!initialized_ || !driver_) {
        return Result::ERR;
    }

    if (!driver_->hasMagnetometer()) {
        return Result::ERR;  // Chip doesn't have magnetometer
    }

    return driver_->initMagnetometer() ? Result::OK : Result::ERR;
}

IMU::Result IMU::ReadMagnetometer(float& mx, float& my, float& mz)
{
    if (!initialized_ || !driver_) {
        return Result::ERR;
    }

    if (!driver_->hasMagnetometer()) {
        return Result::ERR;  // Chip doesn't have magnetometer
    }

    float mag[3];
    if (!driver_->readMagnetometer(mag)) {
        return Result::ERR;
    }

    mx = mag[0];
    my = mag[1];
    mz = mag[2];

    return Result::OK;
}

IMU::Result IMU::ReadIMU9(std::array<int16_t, 3>& gyro_buf,
                          std::array<int16_t, 3>& accel_buf,
                          std::array<float, 3>& mag_buf)
{
    if (!initialized_ || !driver_) {
        return Result::ERR;
    }

    if (!driver_->hasMagnetometer()) {
        return Result::ERR;  // Chip doesn't have magnetometer
    }

    // Read 6-axis data (accel + gyro)
    int16_t accgyr[6];
    driver_->read(accgyr);

    // Copy to output buffers
    accel_buf[0] = accgyr[0];
    accel_buf[1] = accgyr[1];
    accel_buf[2] = accgyr[2];
    gyro_buf[0] = accgyr[3];
    gyro_buf[1] = accgyr[4];
    gyro_buf[2] = accgyr[5];

    // Read magnetometer
    if (!driver_->readMagnetometer(mag_buf.data())) {
        return Result::ERR;
    }

    return Result::OK;
}

int IMU::getMotion9(int16_t* ax, int16_t* ay, int16_t* az,
                    int16_t* gx, int16_t* gy, int16_t* gz,
                    int16_t* mx, int16_t* my, int16_t* mz)
{
    if (!initialized_ || !driver_) {
        return -1;
    }

    // Read 6-axis data (accel X,Y,Z followed by gyro X,Y,Z)
    std::array<int16_t, 6> buf;
    int status = ReadIMU6(buf);
    if (status != 0) {
        return -1;
    }

    *ax = buf[0];
    *ay = buf[1];
    *az = buf[2];
    *gx = buf[3];
    *gy = buf[4];
    *gz = buf[5];

    // Read raw magnetometer data (Teensy MPU9250 API compatible)
    if (driver_->hasMagnetometer()) {
        int16_t mag_raw[3];
        if (driver_->readMagnetometerRaw(mag_raw)) {
            *mx = mag_raw[0];
            *my = mag_raw[1];
            *mz = mag_raw[2];
        } else {
            *mx = *my = *mz = 0;
        }
    } else {
        *mx = *my = *mz = 0;
    }

    return 0;
}

IMU::Result IMU::CalibrateMagnetometer()
{
    if (!initialized_ || !driver_) {
        return Result::ERR;
    }

    if (!driver_->hasMagnetometer()) {
        return Result::ERR;  // Chip doesn't have magnetometer
    }

    return driver_->calibrateMagnetometer() ? Result::OK : Result::ERR;
}

void IMU::SetMagCalibration(float bias_x, float bias_y, float bias_z,
                            float scale_x, float scale_y, float scale_z)
{
    if (initialized_ && driver_ && driver_->hasMagnetometer()) {
        driver_->setMagCalibration(bias_x, bias_y, bias_z, scale_x, scale_y, scale_z);
    }
}

void IMU::GetMagCalibration(float& bias_x, float& bias_y, float& bias_z,
                            float& scale_x, float& scale_y, float& scale_z) const
{
    if (initialized_ && driver_) {
        driver_->getMagCalibration(bias_x, bias_y, bias_z, scale_x, scale_y, scale_z);
    } else {
        bias_x = bias_y = bias_z = 0.0f;
        scale_x = scale_y = scale_z = 1.0f;
    }
}

// ============================================================================
// Private Methods
// ============================================================================

void IMU::DelayNs(uint32_t delay_ns)
{
    dwt_ensureRunning();
    const uint32_t start = DWT->CYCCNT;
    const uint32_t ticks = (delay_ns * us_ticks_) / 1000;
    do {
        dwt_ensureRunning();
    } while ((DWT->CYCCNT - start) < ticks);
}

void IMU::SelectDevice()
{
    digitalWriteFast(cs_pin_name_, LOW);
    DelayNs(SETUP_TIME_NS);
}

void IMU::DeselectDevice()
{
    DelayNs(HOLD_TIME_NS);
    digitalWriteFast(cs_pin_name_, HIGH);
}
