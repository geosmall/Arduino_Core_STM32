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
 * ARDUINO: Betaflight's blackbox device layer (blackbox_io.h, commit f97bdbcf5), SD
 * card only, on asyncfatfs: logs/LOG00001.BFL, LOG00002.BFL, ... Order, as in
 * Betaflight's blackbox.c: blackboxDeviceOpen(); blackboxDeviceBeginLog() until it
 * returns true; blackboxDeviceWrite(), with blackboxDeviceFlush() every
 * iteration; blackboxDeviceEndLog() until true, then blackboxDeviceFlushForce()
 * until true or 200 ms have passed. None of them waits; the card is written by
 * afatfs_poll() in the storage task.
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>

/* ARDUINO: the longest single write. A header line naming every field is the longest
 * thing a log holds: 285 bytes for BlackboxBBL's 25-field table.
 */
#define BLACKBOX_MAX_WRITE_BYTES 1024

bool blackboxDeviceWrite(const uint8_t *data, uint32_t length); // ARDUINO

void blackboxDeviceFlush(void);
bool blackboxDeviceFlushForce(void);
bool blackboxDeviceFlushForceComplete(void);

bool blackboxDeviceOpen(void);

bool blackboxDeviceBeginLog(void);
bool blackboxDeviceEndLog(bool retainLog);

bool isBlackboxDeviceFull(void);
bool isBlackboxDeviceWorking(void);
int32_t blackboxGetLogNumber(void);
