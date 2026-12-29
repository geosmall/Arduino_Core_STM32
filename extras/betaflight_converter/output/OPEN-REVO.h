/*
 * Auto-generated BoardConfig from Betaflight target config
 * Generated: 2026-11-01 08:05:26
 * Generator: betaflight_target_converter.py
 */

#pragma once

// Include ConfigTypes.h from targets/config directory
#include "config/ConfigTypes.h"

// Board: REVO
// Manufacturer: OPEN
// MCU: STM32F405
// Gyro: MPU6500, MPU6000
namespace BoardConfig {
  // Storage: W25Q128FV SPI flash on SPI3
  static constexpr StorageConfig storage{StorageBackend::LITTLEFS, PC12, PC11, PC10, PB3, 8000000, NC_PIN, false, SPI3};

  // IMU: MPU6500, MPU6000 on SPI1
  static constexpr SPIConfig imu_spi{PA7, PA6, PA5, PA4, 8000000, CS_Mode::SOFTWARE, SPI1};
  static constexpr IMUConfig imu{imu_spi, PC4, 1000000, IMUAlignment::CW270_DEG};

  // I2C1: Environmental sensors
  static constexpr I2CConfig sensors{PB9, PB8, 400000, I2C1};

  // USART1: Serial port
  static constexpr UARTConfig uart1{PA9, PA10, 115200, USART1};

  // USART3: Serial port
  static constexpr UARTConfig uart3{PB10, PB11, 115200, USART3};

  // UART4: Serial port
  static constexpr UARTConfig uart4{PA0, PA1, 115200, UART4};

  // USART6: Serial port
  static constexpr UARTConfig uart6{PC6, PC7, 115200, USART6};

  // ADC: Battery voltage and current monitoring
  static constexpr ADCConfig battery{PC2, PC1, 110, 170};

  // Status LEDs
  static constexpr LEDConfig status_leds{PB5, PB4};

  // RC Receiver: USART1 (default — no SERIALRX_UART in config)
  static constexpr RCReceiverConfig rc_receiver{PA10, PA9, 115200, 1000, 300, USART1};

  // Servo outputs - none configured
  namespace Servo {
    static constexpr uint32_t frequency_hz = 50;

    static constexpr ServoConfig servos[] = {};
    static constexpr int num_servos = 0;
  };
  // Motors: ONESHOT125 protocol (125-250 µs)
  namespace Motor {
    static constexpr uint32_t frequency_hz = 2000;
    static constexpr Protocol protocol = Protocol::ONESHOT125;

    // Motor array - hardware timer assignments from Betaflight config
    static constexpr MotorConfig motors[] = {
      {TIM3, PB0, 3, 125, 250, DMA1, 7, 5},  // Motor 1: TIM3_CH3, DMA1 S7
      {TIM3, PB1, 4, 125, 250, DMA1, 2, 5},  // Motor 2: TIM3_CH4, DMA1 S2
      {TIM2, PA3, 4, 125, 250, DMA1, 6, 3},  // Motor 3: TIM2_CH4, DMA1 S6
      {TIM2, PA2, 3, 125, 250, DMA1, 1, 3},  // Motor 4: TIM2_CH3, DMA1 S1
      {TIM5, PA1, 2, 125, 250, DMA1, 4, 6},  // Motor 5: TIM5_CH2, DMA1 S4
      {TIM5, PA0, 1, 125, 250, DMA1, 2, 6},  // Motor 6: TIM5_CH1, DMA1 S2
    };

    static constexpr int num_motors = sizeof(motors) / sizeof(motors[0]);
  };
}