/*
 * BF_Blackbox.h — flight logs to the board's SD card or SPI flash, by the same calls
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Betaflight's blackbox device layer (blackbox/blackbox_io.h has the calls and their
 * order) on BF_SDCard or BF_Flash, whichever the board's target header names:
 *
 *   #include "targets/<BOARD>.h"
 *   #include <BF_Blackbox.h>
 *   motors.Init(...);                          // DShot: before spiInitBusDMA()
 *   bfBlackboxInit<BoardConfig::storage>();    // then any other device on any bus
 *   spiInitBusDMA();                           // once
 *
 * The other device is not linked.
 */

#pragma once

#include <BF_Flash.h>
#include <BF_SDCard.h>

#include "targets/config/ConfigTypes.h"

extern "C" {
#include "blackbox/blackbox_io.h"
}

/* Start the storage a StorageConfig names (bfSdCardInit() or bfFlashInit()) and give it
 * the blackbox calls. False where those refuse; the calls then refuse too. The config is
 * a template argument so that only the device it names is linked.
 */
template <const BoardConfig::StorageConfig &config>
bool bfBlackboxInit()
{
  constexpr StorageBackend backend = config.backend_type;
  constexpr bool sdCard = backend == StorageBackend::BF_SDCARD || backend == StorageBackend::BF_SDCARD_SDMMC;
  static_assert(sdCard || backend == StorageBackend::BF_FLASH,
                "bfBlackboxInit: the board's storage is not BF_SDCARD, BF_SDCARD_SDMMC or BF_FLASH");
  bool ok;

  if constexpr (sdCard) {
    ok = bfSdCardInit(config);
    blackboxDeviceSelect(ok ? &blackboxSDCardDevice : nullptr);
  } else {
    ok = bfFlashInit(config);
    blackboxDeviceSelect(ok ? &blackboxFlashDevice : nullptr);
  }
  return ok;
}
