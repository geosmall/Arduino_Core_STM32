// SPDX-License-Identifier: MIT
// Copyright (c) 2026 George Small
// See the LICENSE file in this library's root directory.

#ifndef DSHOT_OUTPUT_H
#define DSHOT_OUTPUT_H

#include <Arduino.h>
#include "DShot_packet.h"
#include "DShot_ll.h"

class DShotOutput {
public:
  DShotOutput();

  // Add a motor with explicit timer/pin/channel assignment.
  // channel: 1-4 (timer channel number, same as BoardConfig convention).
  // dma_override: optional pre-resolved DMA assignment (for external allocator).
  //   When non-null, bypasses internal DMA lookup. Default: nullptr (auto-resolve).
  // Returns motor index (0-based) on success, -1 on failure.
  int AddMotor(TIM_TypeDef *timer, Pin pin, uint32_t channel,
               DShot::Speed speed = DShot::DSHOT600,
               const DShot::DMAResource *dma_override = nullptr);

  // Initialize from a BoardConfig::Motor::motors array.
  // Calls AddMotor() for each entry, starts all timers, then claims the motors'
  // DMA. Call it before anything that takes free DMA channels (BF_Bus's
  // spiInitBusDMA()): a motor's channel may be fixed (F4/F7, or named in
  // MotorConfig), an SPI bus runs polled if it finds none.
  // False if a motor cannot be added, a DMA channel is already taken (no motor
  // then has output, IsInitFailed() is true and no channel stays claimed), or
  // DMA is already set up (Release() first).
  // If MotorConfig has DMA fields (dma != nullptr), passes them as overrides.
  template<typename MotorArray>
  bool Init(const MotorArray &motors, int count,
            DShot::Speed speed = DShot::DSHOT600)
  {
    if (count > DShot::MAX_MOTORS || _dma_initialized) return false;

    for (int i = 0; i < count; i++) {
      const DShot::DMAResource *override = nullptr;
      DShot::DMAResource dma_res;
      if (motors[i].dma != nullptr) {
        dma_res.dma = motors[i].dma;
        dma_res.stream = motors[i].dma_stream;
#if defined(STM32F4xx) || defined(STM32F7xx)
        // MotorConfig stores channel select as plain index (0-7),
        // convert to LL_DMA_CHANNEL_x register value (index << 25)
        dma_res.channel_sel = motors[i].dma_channel_sel << 25U;
#endif
        override = &dma_res;
      }
      if (AddMotor(motors[i].timer, motors[i].pin, motors[i].channel,
                    speed, override) < 0) {
        return false;
      }
    }

    startTimers();
    _dma_init_failed = !initAllDMA();
    return !_dma_init_failed;
  }

  // Set throttle for one motor (0-2047). Not sent until Send() is called.
  void SetThrottle(int motor_idx, uint16_t throttle, bool telemetry = false);

  // Set throttle for all motors
  void SetAllThrottle(uint16_t throttle, bool telemetry = false);

  // Encode packets, fill DMA buffers, and trigger all DMA transfers
  void Send();

  // Send throttle 0 to all motors
  void Disarm();

  // Send a DShot command to all motors (blocking).
  // Configuration commands (direction, 3D mode, save) are sent 10 times with
  // 1ms between repeats. Beacon commands are sent once with 100ms post-delay.
  // Motors must be disarmed before calling. Uses delay() internally —
  // not suitable for use during active flight control loops.
  void SendCommand(DShot::Command cmd);

  // Send a beacon/beep command (pattern 1-5). Convenience wrapper for
  // SendCommand(CMD_BEEP1..CMD_BEEP5).
  void Beep(uint8_t pattern = 1);

  // Release all DMA streams claimed by this instance.
  // Disables DMA hardware and unclaims streams so they can be reused.
  // Also clears a failed DMA set-up, so the next Send() tries again.
  // The object can be reconfigured with AddMotor()/Init() after Release().
  void Release();

  // Check if all DMA transfers from the last Send() have completed
  bool IsTransferComplete() const;

  // Check if DMA initialization failed (unresolvable stream conflict).
  // Send() does nothing from then on, until Release().
  bool IsInitFailed() const { return _dma_init_failed; }

  // Number of configured motors
  int GetNumMotors() const { return _num_motors; }

private:
  static constexpr int MAX_TIMER_GROUPS = 4;

  struct TimerGroup {
    TIM_TypeDef *timer;
    bool initialized;
    bool use_burst;            // true if DMAR burst mode
    bool burst_claimed;        // this instance holds burst's DMA stream
    DShot::BurstGroup burst;   // burst DMA state (valid only if use_burst)
  };

  TimerGroup _groups[MAX_TIMER_GROUPS];
  int _num_groups;

  DShot::MotorHW _motors[DShot::MAX_MOTORS];
  int _num_motors;
  bool _motor_claimed[DShot::MAX_MOTORS];  // this instance holds the motor's DMA stream
  DShot::Speed _speed;
  bool _timers_started;
  bool _dma_initialized;
  bool _dma_init_failed;

  // Find or create a timer group, returns group index or -1
  int findOrCreateGroup(TIM_TypeDef *timer);

  // Start all timer counters and enable outputs
  void startTimers();

  // Initialize DMA for all motors, once all are registered: from Init(), or
  // from the first Send() when motors were added with AddMotor().
  // Claims streams via dma_claim(), detects conflicts, auto-upgrades to
  // DMAR burst on F4/F7 when cross-group conflicts are found.
  // Returns false on unresolvable conflict, with every stream it claimed released.
  bool initAllDMA();
  bool claimAndInitDMA();

  // Release every DMA stream this instance holds.
  void releaseDMA();

  // Decide burst vs per-channel DMA for a timer group.
  // F4/F7: true when stream conflicts detected (cross-group or UART claim).
  // G4/H7: true when 2+ motors share a timer (stream conservation).
  bool shouldUseBurst(int group_index) const;

  // Convert 1-based channel number to LL_TIM_CHANNEL_CHx constant
  static uint32_t channelToLL(uint32_t channel);

  // Convert 1-based channel number to 0-based index
  static uint8_t channelToIndex(uint32_t channel);
};

#endif // DSHOT_OUTPUT_H
