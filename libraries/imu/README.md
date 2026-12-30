# IMU Library for Arduino_Core_STM32

A C++ interface to Betaflight's gyro drivers. The drivers run on BF_Bus,
Betaflight's bus layer as ported to this core, and are read polled, one
accelerometer read and one gyro read per sample.

Polled reads are a decision, not an omission. Betaflight's data-ready and DMA
read modes are in the drivers, but its DMA mode is safe only with Betaflight's
scheduler lock, which this core's scheduler does not have. Before moving a
flight sketch off polled reads, read `doc/INTERRUPT_PRIORITIES.md` ("If you
want to move the gyro from polled to data-ready reads").

## Supported chips

| Family | Chips (WHO_AM_I) | Betaflight driver |
|--------|------------------|-------------------|
| ICM-426xx | ICM-42605 (0x42), ICM-42688-P (0x47), IIM-42653 (0x56) | `accgyro_spi_icm426xx.c` |
| MPU-6000 | MPU-6000 (0x68) | `accgyro_spi_mpu6000.c` |
| MPU-9250 | MPU-9250 (0x71), MPU-9255 (0x73) | `accgyro_spi_mpu9250.c` |
| ICM-206xx | ICM-20602 (0x12), ICM-20608-G (0xAF), ICM-20689 (0x98) | `accgyro_spi_icm20689.c` |
| BMI270 | BMI270 (CHIP_ID 0x24) | `accgyro_spi_bmi270.c` |

The ICM-20601 (0xAC) is detected, but Betaflight has no accelerometer driver
for it, so `Init()` refuses it.

The BMI270's set-up uploads Bosch's configuration file
(`src/lib/BoschSensortec/BMI270-Sensor-API/`, BSD-3-Clause).

Gyro and accelerometer only. There is no magnetometer: the MPU-9250's AK8963
is not read. There is also no I2C, no FIFO and no self-test.

## Usage

Construct the `SPIClass` with its SPI peripheral and pins, as every target's
`BoardConfig::imu.spi` names them. `Init()` takes them from the bus and drives
it with BF_Bus, so do not call `spi.begin()` for an IMU bus. If the bus was
constructed without its peripheral, `Init()` refuses it.

```cpp
#include <IMU.h>
#include "targets/NUCLEO_F411RE_HIL001.h"

static SPIClass spi_bus(BoardConfig::imu.spi.instance,
                        BoardConfig::imu.spi.mosi_pin,
                        BoardConfig::imu.spi.miso_pin,
                        BoardConfig::imu.spi.sclk_pin,
                        BoardConfig::imu.spi.get_ssel_pin());
static IMU imu;

void setup() {
  // Detects the chip, sets it up and applies Preset::BALANCED.
  if (imu.Init(spi_bus, BoardConfig::imu) != IMU::Result::OK) {
    while (1) {}
  }
}

void loop() {
  std::array<int16_t, 6> buf;      // accel X Y Z, gyro X Y Z (raw)
  if (imu.ReadIMU6(buf) == 0) {
    float ax_g   = buf[0] / imu.GetAccelSensitivity();
    float gx_dps = buf[3] / imu.GetGyroSensitivity();
  }
}
```

`getMotion6(&ax, &ay, &az, &gx, &gy, &gz)` wraps `ReadIMU6()` for code
written against the MPU6050 interface.

## SPI clocks

The drivers set their own clocks, as in Betaflight:

| Chip | Detection | Registers | Sensor reads |
|------|-----------|-----------|--------------|
| ICM-426xx | 1 MHz | 24 MHz | 24 MHz |
| MPU-6000, MPU-9250 | 1 MHz | 1 MHz | 20 MHz |
| ICM-206xx | 1 MHz | 8 MHz | 8 MHz |
| BMI270 | 1 MHz | 10 MHz | 10 MHz |

`Init(spi, BoardConfig::imu)` takes two values from the target:
- `setup_freq_hz`: the detection clock. Only 0 or 1 MHz is accepted.
- `max_freq_hz`: a cap for boards whose wiring can't carry the chip's clock,
  applied to every transfer after the chip's set-up. 0 means no cap. On an
  ICM-426xx, applying BALANCED runs that set-up again, at the chip's clock.

The three-argument `Init(spi, cs_pin, freq)` detects at 1 MHz with no cap and
ignores `freq`.

## Presets

`Init()` applies `Preset::BALANCED`, and `ApplyPreset()` switches to another.
Every preset sets ±2000 dps and ±16 g. The output data rates (gyro/accel, Hz)
are:

| Preset | ICM-426xx | MPU-6000 | ICM-206xx, MPU-9250 | BMI270 |
|--------|-----------|----------|---------------------|--------|
| SAFE | 1000/1000 | 1000/1000 | 1000/1000 | 3200/800 |
| SMOOTH | 4000/1000 | 1000/1000 | 1000/1000 | 3200/800 |
| BALANCED | 4000/4000 | 4000/1000 | 8000/1000 | 3200/800 |
| ACRO | 8000/1000 | 8000/1000 | 8000/1000 | 3200/800 |

On the ICM-426xx, BALANCED is Betaflight's set-up at INav's 4 kHz: a soft
reset, then Betaflight's per-chip anti-alias filters on the gyro and the
accelerometer (258 Hz; 249 Hz on the ICM-42605), with the UI filter order and
the gyro notch filter at the chip's defaults. SAFE, SMOOTH and ACRO write our
own anti-alias and UI filters, with the notch and the accelerometer's
anti-alias filter off. Their gyro anti-alias values are the ICM-42688-P's; the
ICM-42605 decodes them to a lower corner, so it keeps Betaflight's. On the
BMI270 every preset keeps Betaflight's set-up (rates and filters) and sets
only the ranges.
`imu_presets.md` and `imu_hal.md` give the filter settings and the design
behind them.

## Further API

- `SetGyroFSR_Ex()`, `SetAccelFSR_Ex()`: full-scale range on every chip. These
  also update `GetGyroSensitivity()` and `GetAccelSensitivity()`.
- `EnableDataReadyInt()`, `DisableDataReadyInt()`: data-ready on the chip's
  INT pin. Attach the handler with `attachInterrupt()`.
- `GetChipType()`, `GetWhoAmI()`, `GetChipName()`: the detected chip.
- `ReadReg_Ex()`, `WriteReg_Ex()`, `WriteRegVerify_Ex()`: raw register access
  at the chip's register clock (on the BMI270, without its dummy byte). On an
  ICM-426xx this reaches the user bank
  selected in `REG_BANK_SEL` (0x76). Every other call leaves bank 0 selected,
  so select bank 0 again after using another bank.

## Layout

- `src/IMU.h`, `src/IMU.cpp`: the C++ interface.
- `src/arduino/`: the glue to the drivers:
  - `imu_dev.c`: a static pool of devices, detection and the presets.
  - `imu_target.h`: the drivers this build enables.
  - `imu_gyro.h`: the gyro configuration the drivers read.
- `src/drivers/accgyro/`: Betaflight's drivers. Changes from Betaflight are
  marked `ARDUINO:`.
- `src/lib/BoschSensortec/BMI270-Sensor-API/`: the BMI270's configuration
  file, from Betaflight's copy of Bosch's BMI270-Sensor-API (BSD-3-Clause).

## Validation

These test sketches are in the workspace's `tests/`:
- `IMU_RegDump_HW`: dumps every configuration register after `Init()`, the
  preset and the FSR setters. It is compared per board with the baselines in
  `IMU_RegDump_HW/baseline/`.
- `IMU_HW`: init, detection, preset, streaming and sensitivities.
- `ICM426xx_ODR_HW`: the ICM-426xx output data rates and data-ready interrupt,
  measured.

Results are recorded in `tests/HW_TEST_STATUS.md`.

## License

GNU General Public License v3 (see `LICENSE`): the drivers are Betaflight's
(GPL v3). The BMI270 configuration file is Bosch's (BSD-3-Clause, `LICENSE`
in its directory). The Arduino core itself remains LGPL v2.1.
