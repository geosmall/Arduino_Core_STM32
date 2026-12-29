/*
 * This file is part of Cleanflight and Betaflight.
 *
 * Cleanflight and Betaflight are free software. You can redistribute
 * this software and/or modify this software under the terms of the
 * GNU General Public License as published by the Free Software
 * Foundation, either version 3 of the License, or (at your option)
 * any later version.
 *
 * Cleanflight and Betaflight are distributed in the hope that they
 * will be useful, but WITHOUT ANY WARRANTY; without even the implied
 * warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this software.
 *
 * If not, see <http://www.gnu.org/licenses/>.
 */

/*
 * Author: Chris Hockuba (https://github.com/conkerkh)
 */

/*
 * ARDUINO: Betaflight's USB mass-storage mode (drivers/usb_msc.h, commit f97bdbcf5): on
 * request the board restarts as a USB drive that is its SD card. SD card only; no
 * button and no activity LED. bfMscStart() (BF_SDCard.h) starts it.
 *
 * Built where the USB interface is CDC on an OTG core (F4, F7, H7): the mode takes
 * the core's USB set-up over from the serial port. The endpoint FIFO sizes the core
 * sets for CDC serve it too: 64 words for endpoint 1 in, as Betaflight has.
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>

#include "stm32_def.h"

#if defined(USBCON) && defined(USBD_USE_CDC) && !defined(USB) && (defined(USB_OTG_FS) || defined(USB_OTG_HS))
#define USE_USB_MSC

#include "msc/usbd_storage.h"

bool mscCheckBootAndReset(void);
uint8_t mscStart(USBD_MSC_StorageType *storage); // ARDUINO: the storage given, not from parameter groups
void systemResetToMsc(void);
void systemResetFromMsc(void);
void mscSetActive(void);
void mscTask(void);

// ARDUINO: ms since the PC last read or wrote a block, or since the start
uint32_t mscIdleMs(void);
// ARDUINO: the PC has ejected the drive (arduino/bf_msc_class.c)
bool mscEjected(void);
#endif
