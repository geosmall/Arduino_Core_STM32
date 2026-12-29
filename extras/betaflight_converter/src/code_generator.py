"""
C++ BoardConfig code generator.
"""

from dataclasses import dataclass
from typing import List, Dict, Optional
from pathlib import Path
import datetime

from betaflight_config import BetaflightConfig
from validator import ConfigValidator, ValidatedMotor
from dma_mapping import resolve_dma, _get_family


class BoardConfigGenerator:
    """Generates C++ BoardConfig header from validated configuration."""

    def __init__(self, bf_config: BetaflightConfig, validator: ConfigValidator):
        """Initialize generator with validated config."""
        self.bf_config = bf_config
        self.validator = validator

    def generate(self) -> str:
        """Generate complete BoardConfig C++ header."""
        lines = []

        # Header
        lines.append(self._generate_header())

        # Include guard and includes
        lines.append("#pragma once")
        lines.append("")
        lines.append("// Include ConfigTypes.h from targets/config directory")
        lines.append('#include "config/ConfigTypes.h"')
        lines.append("")

        # Comment with source info
        lines.append(self._generate_source_comment())

        # Namespace
        lines.append("namespace BoardConfig {")

        # Storage
        storage_code = self._generate_storage()
        if storage_code:
            lines.append(storage_code)

        # IMU
        imu_code = self._generate_imu()
        if imu_code:
            lines.append(imu_code)

        # I2C
        i2c_code = self._generate_i2c()
        if i2c_code:
            lines.append(i2c_code)

        # UARTs
        uart_code = self._generate_uarts()
        if uart_code:
            lines.append(uart_code)

        # ADC
        adc_code = self._generate_adc()
        if adc_code:
            lines.append(adc_code)

        # LEDs
        led_code = self._generate_leds()
        if led_code:
            lines.append(led_code)

        # RC Receiver
        rc_receiver_code = self._generate_rc_receiver()
        if rc_receiver_code:
            lines.append(rc_receiver_code)

        # Servos
        servo_code = self._generate_servos()
        if servo_code:
            lines.append(servo_code)

        # Motors
        motor_code = self._generate_motors()
        if motor_code:
            lines.append(motor_code)

        lines.append("}")  # End namespace

        return "\n".join(lines)

    def _generate_header(self) -> str:
        """Generate file header comment."""
        return f"""/*
 * Auto-generated BoardConfig from Betaflight target config
 * Generated: {datetime.datetime.now().strftime('%Y-%m-%d %H:%M:%S')}
 * Generator: betaflight_target_converter.py
 */
"""

    def _generate_source_comment(self) -> str:
        """Generate comment with source file info."""
        lines = [
            f"// Board: {self.bf_config.board_name}",
            f"// Manufacturer: {self.bf_config.manufacturer_id}",
            f"// MCU: {self.bf_config.mcu_type}",
        ]

        # Add detected sensors
        gyro_chips = self.bf_config.get_gyro_chips()
        if gyro_chips:
            lines.append(f"// Gyro: {', '.join(gyro_chips)}")

        return "\n".join(lines)

    def _generate_storage(self) -> Optional[str]:
        """Generate StorageConfig."""
        # Check for flash or SD card
        flash_cs = self.bf_config.get_resources('FLASH_CS')
        sdcard_cs = self.bf_config.get_resources('SDCARD_CS')

        if not flash_cs and not sdcard_cs:
            return self._generate_sdio_storage()

        # Get SPI bus for storage
        blackbox_device = self.bf_config.settings.get('blackbox_device')

        if flash_cs and (blackbox_device == 'SPIFLASH' or not sdcard_cs):
            # Use SPI flash
            cs_pin = self.bf_config.convert_pin_format(flash_cs[0].pin)
            backend = "StorageBackend::LITTLEFS"
            detect = "NC_PIN, false"
            comment = "W25Q128FV SPI flash"

            # Get SPI bus number
            flash_spi_bus = int(self.bf_config.settings.get('flash_spi_bus', '2'))
            spi_buses = self.validator.validate_spi_buses()
            spi_bus = next((b for b in spi_buses if b.bus_num == flash_spi_bus), None)

            if not spi_bus:
                return f"  // ERROR: Could not find SPI{flash_spi_bus} for flash"

        elif sdcard_cs:
            # Use SD card
            cs_pin = self.bf_config.convert_pin_format(sdcard_cs[0].pin)
            backend = "StorageBackend::BF_SDCARD"
            detect = self._sdcard_detect()
            comment = "SD card"

            # Get SPI bus number
            sdcard_spi_bus = int(self.bf_config.settings.get('sdcard_spi_bus', '3'))
            spi_buses = self.validator.validate_spi_buses()
            spi_bus = next((b for b in spi_buses if b.bus_num == sdcard_spi_bus), None)

            if not spi_bus:
                return f"  // ERROR: Could not find SPI{sdcard_spi_bus} for SD card"
        else:
            return None

        lines = [
            f"  // Storage: {comment} on {spi_bus.bus_name}",
            f"  static constexpr StorageConfig storage{{{backend}, {spi_bus.mosi}, {spi_bus.miso}, {spi_bus.sclk}, {cs_pin}, 8000000, {detect}, {spi_bus.bus_name}}};",
            ""
        ]

        return "\n".join(lines)

    def _sdcard_detect(self) -> str:
        """StorageConfig's detect_pin and detect_inverted."""
        detect = self.bf_config.get_resources('SDCARD_DETECT')
        if not detect:
            return "NC_PIN, false"
        pin = self.bf_config.convert_pin_format(detect[0].pin)
        inverted = self.bf_config.settings.get('sdcard_detect_inverted') == '1'
        return f"{pin}, {'true' if inverted else 'false'}"

    # SDMMC1 pins supported by StorageBackend::BF_SDCARD_SDMMC (fixed in the library)
    SDMMC1_PINS = {'CK': 'PC12', 'CMD': 'PD2', 'D0': 'PC8',
                   'D1': 'PC9', 'D2': 'PC10', 'D3': 'PC11'}

    def _generate_sdio_storage(self) -> Optional[str]:
        """Generate StorageConfig for an SD card on SDMMC1, 4-bit."""
        pins = {}
        for signal in self.SDMMC1_PINS:
            resources = self.bf_config.get_resources(f'SDIO_{signal}')
            if resources:
                pins[signal] = self.bf_config.convert_pin_format(resources[0].pin)
        if not pins:
            return None

        if (pins != self.SDMMC1_PINS
                or self.bf_config.settings.get('sdio_device') != '1'
                or self.bf_config.settings.get('sdio_use_4bit') != '1'
                or not self.bf_config.mcu_type.startswith('STM32H7')):
            return "  // ERROR: SDIO storage is supported on STM32H7 SDMMC1, 4-bit, only\n"

        lines = [
            "  // Storage: SD card on SDMMC1, 4-bit (CK PC12, CMD PD2, D0-D3 PC8-PC11)",
            "  static constexpr StorageConfig storage{StorageBackend::BF_SDCARD_SDMMC, "
            f"NC_PIN, NC_PIN, NC_PIN, NC_PIN, 25000000, {self._sdcard_detect()}}};",
            ""
        ]

        return "\n".join(lines)

    def _generate_imu(self) -> Optional[str]:
        """Generate IMUConfig."""
        gyro_cs = self.bf_config.get_resources('GYRO_CS')
        if not gyro_cs:
            return None

        cs_pin = self.bf_config.convert_pin_format(gyro_cs[0].pin)

        # Get interrupt pin
        gyro_exti = self.bf_config.get_resources('GYRO_EXTI')
        int_pin = self.bf_config.convert_pin_format(gyro_exti[0].pin) if gyro_exti else "0"

        # Get SPI bus
        gyro_spi_bus = int(self.bf_config.settings.get('gyro_1_spibus', '1'))
        spi_buses = self.validator.validate_spi_buses()
        spi_bus = next((b for b in spi_buses if b.bus_num == gyro_spi_bus), None)

        if not spi_bus:
            return f"  // ERROR: Could not find SPI{gyro_spi_bus} for IMU"

        # Get sensor chips
        chips = self.bf_config.get_gyro_chips()
        chip_comment = ", ".join(chips) if chips else "IMU"

        # Chip-to-board alignment from GYRO_1_ALIGN. Default to CW0_DEG when the
        # source config doesn't specify one. Values come straight from the parser
        # and match IMUAlignment enum names; unknown/non-cardinal values (e.g.
        # Betaflight's ALIGN_CUSTOM) fall back to CW0_DEG with a TODO comment.
        VALID_ALIGNMENTS = {
            'CW0_DEG', 'CW90_DEG', 'CW180_DEG', 'CW270_DEG',
            'CW0_DEG_FLIP', 'CW90_DEG_FLIP', 'CW180_DEG_FLIP', 'CW270_DEG_FLIP',
        }
        raw_align = self.bf_config.settings.get('gyro_1_sensor_align', 'CW0_DEG')
        if raw_align in VALID_ALIGNMENTS:
            align_token = f"IMUAlignment::{raw_align}"
            align_comment = None
        else:
            align_token = "IMUAlignment::CW0_DEG"
            align_comment = (f"  // TODO: GYRO_1_ALIGN={raw_align} is not a "
                             "cardinal orientation; review against IMUAlignment enum.")

        lines = [
            f"  // IMU: {chip_comment} on {spi_bus.bus_name}",
            f"  static constexpr SPIConfig imu_spi{{{spi_bus.mosi}, {spi_bus.miso}, {spi_bus.sclk}, {cs_pin}, 8000000, CS_Mode::SOFTWARE, {spi_bus.bus_name}}};",
        ]
        if align_comment:
            lines.append(align_comment)
        lines.append(
            f"  static constexpr IMUConfig imu{{imu_spi, {int_pin}, 1000000, {align_token}}};"
        )
        lines.append("")

        return "\n".join(lines)

    def _generate_i2c(self) -> Optional[str]:
        """Generate I2CConfig."""
        i2c_buses = self.validator.validate_i2c_buses()
        if not i2c_buses:
            return None

        lines = []

        # Common I2C usage patterns (based on typical flight controller configurations)
        i2c_usage = {
            1: ("Airspeed sensor, external compass", "airspeed"),
            2: ("Barometer, compass", "baro"),
            3: ("External sensors", "i2c3"),
            4: ("External sensors", "i2c4"),
        }

        for bus in i2c_buses:
            usage_desc, var_name = i2c_usage.get(bus.bus_num, ("External sensors", f"i2c{bus.bus_num}"))

            # If only one I2C bus, use generic name
            if len(i2c_buses) == 1:
                var_name = "sensors"
                usage_desc = "Environmental sensors"

            lines.append(f"  // {bus.bus_name}: {usage_desc}")
            lines.append(f"  static constexpr I2CConfig {var_name}{{{bus.sda}, {bus.scl}, 400000, {bus.bus_name}}};")
            lines.append("")

        return "\n".join(lines)

    def _generate_uarts(self) -> Optional[str]:
        """Generate UARTConfig."""
        uarts = self.validator.validate_uarts()
        if not uarts:
            return None

        lines = []
        for uart in uarts:
            # Determine usage from serial config
            usage = f"UART{uart.uart_num}"
            lines.append(f"  // {uart.uart_name}: Serial port")
            lines.append(f"  static constexpr UARTConfig uart{uart.uart_num}{{{uart.tx}, {uart.rx}, 115200, {uart.uart_name}}};")
            lines.append("")

        return "\n".join(lines)

    def _generate_adc(self) -> Optional[str]:
        """Generate ADC config for battery monitoring."""
        adc_batt = self.bf_config.get_resources('ADC_BATT')
        adc_curr = self.bf_config.get_resources('ADC_CURR')

        if not adc_batt and not adc_curr:
            return None

        vbat_pin = self.bf_config.convert_pin_format(adc_batt[0].pin) if adc_batt else "0"
        curr_pin = self.bf_config.convert_pin_format(adc_curr[0].pin) if adc_curr else "0"

        # Get scales from settings
        vbat_scale = self.bf_config.settings.get('vbat_scale', '110')
        ibata_scale = self.bf_config.settings.get('ibata_scale', '170')

        lines = [
            "  // ADC: Battery voltage and current monitoring",
            f"  static constexpr ADCConfig battery{{{vbat_pin}, {curr_pin}, {vbat_scale}, {ibata_scale}}};",
            ""
        ]

        return "\n".join(lines)

    def _generate_leds(self) -> Optional[str]:
        """Generate LEDConfig for status LEDs."""
        led_resources = self.bf_config.get_resources('LED')

        if not led_resources:
            return None

        # Get up to 2 LED pins
        led_pins = []
        for led in sorted(led_resources, key=lambda r: r.index)[:2]:
            pin = self.bf_config.convert_pin_format(led.pin)
            led_pins.append(pin)

        # Construct LEDConfig
        if len(led_pins) == 1:
            config_line = f"  static constexpr LEDConfig status_leds{{{led_pins[0]}}};"
        else:
            config_line = f"  static constexpr LEDConfig status_leds{{{led_pins[0]}, {led_pins[1]}}};"

        lines = [
            "  // Status LEDs",
            config_line,
            ""
        ]

        return "\n".join(lines)

    def _generate_rc_receiver(self) -> Optional[str]:
        """Generate RCReceiverConfig for dRehmFlight compatibility."""
        uarts = self.validator.validate_uarts()

        # Use SERIALRX_UART from Betaflight config if defined, else UART1
        rx_uart_num = self.bf_config.get_serialrx_uart() or 1
        rx_uart = next((u for u in uarts if u.uart_num == rx_uart_num), None)
        if not rx_uart:
            return None

        comment = f"  // RC Receiver: USART{rx_uart_num} (from SERIALRX_UART)" if rx_uart_num != 1 else \
                  "  // RC Receiver: USART1 (default — no SERIALRX_UART in config)"
        lines = [
            comment,
            f"  static constexpr RCReceiverConfig rc_receiver{{{rx_uart.rx}, {rx_uart.tx}, 115200, 1000, 300, {rx_uart.uart_name}}};",
            ""
        ]
        return "\n".join(lines)

    def _generate_servos(self) -> Optional[str]:
        """Generate Servo namespace with servo array (ServoManager compatible).

        Always generates the namespace even if no servos configured, so sketches
        can check BoardConfig::Servo::num_servos at compile time.
        """
        servos = self.validator.validate_servos()

        if not servos:
            # Generate empty Servo namespace for targets without servos
            lines = [
                "  // Servo outputs - none configured",
                "  namespace Servo {",
                "    static constexpr uint32_t frequency_hz = 50;",
                "",
                "    static constexpr ServoConfig servos[] = {};",
                "    static constexpr int num_servos = 0;",
                "  };",
            ]
            return "\n".join(lines)

        # Servos use standard PWM (50 Hz, 1000-2000 µs)
        frequency_hz = 50
        min_us, max_us = 1000, 2000

        lines = [
            "  // Servo outputs - 50 Hz PWM for standard servos",
            "  namespace Servo {",
            f"    static constexpr uint32_t frequency_hz = {frequency_hz};",
            ""
        ]

        # Generate servo array
        lines.append("    static constexpr ServoConfig servos[] = {")

        for servo in sorted(servos, key=lambda s: s.index):
            lines.append(f"      {{{servo.timer}, {servo.pin_arduino}, {servo.channel}, {min_us}, {max_us}}},  // Servo {servo.index}: {servo.channel_label}")

        lines.append("    };")
        lines.append("")
        lines.append("    static constexpr int num_servos = sizeof(servos) / sizeof(servos[0]);")
        lines.append("  };")  # End Servo namespace

        return "\n".join(lines)

    def _generate_motors(self) -> Optional[str]:
        """Generate Motor namespace with motor array and optional DMA overrides."""
        motors = self.validator.validate_motors()
        if not motors:
            return None

        # Betaflight config.h does not fix the motor protocol (it is a runtime
        # setting, default DShot600), so the generated target picks OneShot125:
        # analog PWM that any OneShot-capable ESC accepts. A target validated on
        # DShot600 (which this core supports) is switched by hand.
        # 2 kHz is a practical rate that works with most ESCs (max theoretical is 4 kHz)
        protocol = 'ONESHOT125'
        frequency_hz = 2000
        min_us, max_us = (125, 250)

        lines = [
            f"  // Motors: {protocol} protocol (125-250 µs)",
            "  namespace Motor {",
            f"    static constexpr uint32_t frequency_hz = {frequency_hz};",
            f"    static constexpr Protocol protocol = Protocol::{protocol};",
            ""
        ]

        # Generate motor array
        lines.append("    // Motor array - hardware timer assignments from Betaflight config")
        lines.append("    static constexpr MotorConfig motors[] = {")

        for motor in sorted(motors, key=lambda m: m.index):
            # Look up dma_opt from timer_pin_map
            dma_opt = -1
            tpm_entry = self.bf_config.timer_pin_map.get(motor.pin_bf)
            if tpm_entry:
                dma_opt = tpm_entry.dma_opt

            # Resolve DMA assignment
            dma = resolve_dma(self.bf_config.mcu_type, motor.timer,
                              motor.channel, dma_opt)

            if dma:
                # G4 DMA is channel-based: dma.stream holds the LL value,
                # 0-7 for channels 1-8. F4/F7/H7 streams are numbered 0-7.
                if _get_family(self.bf_config.mcu_type) == 'G4':
                    dma_label = (f"DMA{dma.controller} Ch{dma.stream + 1} "
                                 f"(LL value {dma.stream})")
                else:
                    dma_label = f"DMA{dma.controller} S{dma.stream}"
                lines.append(
                    f"      {{{motor.timer}, {motor.pin_arduino}, {motor.channel}, "
                    f"{min_us}, {max_us}, DMA{dma.controller}, {dma.stream}, "
                    f"{dma.channel_sel}}},  // Motor {motor.index}: "
                    f"{motor.channel_label}, "
                    f"{dma_label}"
                )
            else:
                lines.append(
                    f"      {{{motor.timer}, {motor.pin_arduino}, {motor.channel}, "
                    f"{min_us}, {max_us}}},  // Motor {motor.index}: "
                    f"{motor.channel_label}"
                )

        lines.append("    };")
        lines.append("")
        lines.append("    static constexpr int num_motors = sizeof(motors) / sizeof(motors[0]);")
        lines.append("  };")  # End Motor namespace

        return "\n".join(lines)

    def _get_protocol_frequency(self, protocol: str) -> int:
        """Get PWM frequency for protocol."""
        protocol_map = {
            'PWM': 50,
            'ONESHOT125': 1000,
            'ONESHOT42': 2000,
            'MULTISHOT': 8000,
            'DSHOT150': 1000,  # Placeholder
            'DSHOT300': 1000,  # Placeholder
            'DSHOT600': 1000,  # Placeholder
        }
        return protocol_map.get(protocol, 1000)

    def _get_protocol_pulse_range(self, protocol: str) -> tuple:
        """Get min/max pulse widths for protocol."""
        protocol_map = {
            'PWM': (1000, 2000),
            'ONESHOT125': (125, 250),
            'ONESHOT42': (42, 84),
            'MULTISHOT': (5, 25),
            'DSHOT150': (0, 0),  # Digital
            'DSHOT300': (0, 0),  # Digital
            'DSHOT600': (0, 0),  # Digital
        }
        return protocol_map.get(protocol, (125, 250))

    def save(self, output_path: Path):
        """Generate and save to file."""
        code = self.generate()
        with open(output_path, 'w') as f:
            f.write(code)
