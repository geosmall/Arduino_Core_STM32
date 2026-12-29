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
 *
 * Author: Chris Hockuba (https://github.com/conkerkh)
 */

#pragma once

#include "usbd_def.h"
#include "usbd_msc.h"

// ARDUINO: ST's names in the core's USB library (V2.11.1), Betaflight's platform/usb_msc_storage.h
typedef USBD_StorageTypeDef USBD_MSC_StorageType;
typedef uint16_t usbd_msc_block_size_t;
#define USBD_MSC_INQUIRY_DATA_LEN 36

#ifdef USE_SDCARD_SDIO
extern USBD_MSC_StorageType USBD_MSC_MICRO_SDIO_fops;
#endif
extern USBD_MSC_StorageType USBD_MSC_MICRO_SD_SPI_fops;
