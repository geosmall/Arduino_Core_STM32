/*
 * BoardConfig for the BetaFPV G473 V2 flight controller (BEFH, BETAFPVG473_V2)
 *
 * Seeded by hand from Betaflight's BETAFPVG473_V2 config
 * (betaflight/config src/configs/BETAFPVG473_V2/config.h, commit 17b73b3);
 * hand-maintained like every target header. Board entry:
 * FlightCtr:pnum=BEFH_BETAFPVG473_V2 (its LEDs and SPI chip select differ
 * from the V1's, whose LED pins are the V2's gyro data-ready and chip select).
 *
 * V2 units come with different gyros: Betaflight's config lists the
 * ICM-42688-P and LSM6DSK320X; the unit here carries a BMI270.
 */

#pragma once

#include "config/ConfigTypes.h"

// Board: BETAFPVG473_V2
// Manufacturer: BEFH
// MCU: STM32G47X (Betaflight builds it as STM32G474)
namespace BoardConfig {
  // Storage: SPI flash on SPI3, CS PC13 (FLASH_CS_PIN). The chip varies by
  // unit: the V2 archived in June reported JEDEC 0x852018 (Puya PY25Q128HA).
  static constexpr StorageConfig storage{StorageBackend::BF_FLASH, PB5, PB4, PB3, PC13, 8000000, NC_PIN, false, SPI3};

  // IMU on SPI1: CS PC14 (GYRO_1_CS_PIN), data ready PC15 (GYRO_1_EXTI_PIN).
  // Alignment: Betaflight's GYRO_1_ALIGN CW180_DEG is for the ICM-42688-P.
  // NOT VERIFIED for the BMI270: settle from the unit's diff all and the IMU
  // alignment bench procedure before any flight.
  static constexpr SPIConfig imu_spi{PA7, PA6, PA5, PC14, 8000000, CS_Mode::SOFTWARE, SPI1};
  static constexpr IMUConfig imu{imu_spi, PC15, 1000000, IMUAlignment::CW180_DEG};

  // I2C1: Environmental sensors
  static constexpr I2CConfig sensors{PB7, PA15, 400000};

  // USART1: Serial port
  static constexpr UARTConfig uart1{PA9, PA10, 115200};

  // LPUART1: Serial port
  static constexpr UARTConfig uart2{PA2, PA3, 115200};

  // USART3: Serial port
  static constexpr UARTConfig uart3{PB10, PB11, 115200};

  // UART4: Serial port
  static constexpr UARTConfig uart4{PC10, PC11, 115200};

  // ADC: battery voltage PA0, current PA1 (Betaflight default vbat_scale 110,
  // DEFAULT_CURRENT_METER_SCALE 750)
  static constexpr ADCConfig battery{PA0, PA1, 110, 750};

  // Status LEDs: LED0 PB6, LED1 PC4
  static constexpr LEDConfig status_leds{PB6, PC4};

  // RC Receiver on USART3 (SERIALRX_UART)
  static constexpr RCReceiverConfig rc_receiver{PB11, PB10, 115200, 1000, 300, USART3};

  // Servo outputs - none configured
  namespace Servo {
    static constexpr uint32_t frequency_hz = 50;

    static constexpr ServoConfig servos[] = {};
    static constexpr int num_servos = 0;
  };
  // Motors: DSHOT600. Timers: occurrence 1 of each pin in Betaflight's G4
  // timer table (platform/STM32/timer_stm32g4xx.c fullTimerHardware), as
  // the V2 config's TIMER_PIN_MAP selects; DMA options 2-5 as the V1's.
  namespace Motor {
    static constexpr uint32_t frequency_hz = 2000;
    static constexpr Protocol protocol = Protocol::DSHOT600;

    static constexpr MotorConfig motors[] = {
      {TIM3, PB0, 3, 125, 250, DMA1, 2, 0},  // Motor 1: TIM3_CH3, DMA1 Ch3 (LL value 2)
      {TIM3, PB1, 4, 125, 250, DMA1, 3, 0},  // Motor 2: TIM3_CH4, DMA1 Ch4 (LL value 3)
      {TIM3, PC6, 1, 125, 250, DMA1, 4, 0},  // Motor 3: TIM3_CH1, DMA1 Ch5 (LL value 4)
      {TIM3, PA4, 2, 125, 250, DMA1, 5, 0},  // Motor 4: TIM3_CH2, DMA1 Ch6 (LL value 5)
    };

    static constexpr int num_motors = sizeof(motors) / sizeof(motors[0]);
  };
}
