# IMU Library Examples

Each example takes its board's IMU pins from a target header (`targets/*.h`)
and constructs its `SPIClass` with the SPI peripheral the target names. The
library drives that bus itself, so none of the examples call `spi.begin()`.

| Example | Shows | Targets | Output |
|---------|-------|---------|--------|
| `Polled_FlightController` | A fixed-rate polled loop on `Preset::BALANCED`, the dRehmFlight pattern | NERO, BlackPill F411CE, NUCLEO-F411RE (HIL-001) | Serial |
| `Interrupt_DataReady` | Reads on the chip's data-ready interrupt (INT pin, `attachInterrupt()`), `Preset::SAFE` | NERO, BlackPill F411CE, NUCLEO-F411RE (HIL-001) | Serial |
| `ICM42688P_Advanced` | ICM-42688-P register access: ODR, anti-alias and UI filters, register banks, FSR | BlackPill F411CE, NUCLEO-F411RE (HIL-001) | Serial |
| `ICM20602_Advanced` | ICM-206xx register access: DLPF, sample-rate divider, FSR | NERO | RTT |
| `dev/imu-polled-bf` | `Preset::ACRO` with the ICM-42688-P filters written as Betaflight sets them | BlackPill F411CE, NUCLEO-F411RE (HIL-001) | Serial |

`ICM20602_Advanced` does not build at present: it calls `CI_LOG()` and
`CI_PRINTF()` without including `ci_log.h`.

## Running

From the workspace root, with the board identified (`/rig`):

```bash
# Serial examples, J-Link rigs
./ci/saflash.sh Arduino_Core_STM32/libraries/imu/examples/Polled_FlightController

# The same on a BlackPill F411CE
./ci/saflash.sh Arduino_Core_STM32/libraries/imu/examples/Polled_FlightController \
  STM32_Robotics:stm32:GenF4:pnum=BLACKPILL_F411CE

# RTT example on the NERO
./ci/aflash.sh Arduino_Core_STM32/libraries/imu/examples/ICM20602_Advanced \
  STM32_Robotics:stm32:FlightCtr:pnum=BKMN_NERO,usb=none --use-rtt
```

The NERO holds a UF2 bootloader at 0x08000000, and both scripts flash there.
Save its flash first and restore it after.

## Polling or interrupt

A flight loop that runs at a fixed rate polls: `ReadIMU6()` once per loop,
with the preset's gyro rate at or above the loop rate. BALANCED gives
2 kHz / 200 Hz on the ICM-426xx for a 2 kHz loop. The data-ready interrupt
suits a loop that should run only when a new sample is there, and needs the
chip's INT pin wired (`BoardConfig::imu.int_pin`).

## Hardware tests

The tests that check the library on hardware are in the workspace's `tests/`,
not here: `IMU_RegDump_HW` (every configuration register, compared with a
per-board baseline), `IMU_HW` and `ICM426xx_ODR_HW`. See the library's
`README.md`.
