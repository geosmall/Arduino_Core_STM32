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
 * ARDUINO: Betaflight's blackbox device layer (blackbox_io.h, commit f97bdbcf5) for an
 * SD card (asyncfatfs: logs/LOG00001.BFL, LOG00002.BFL, ...) or an SPI flash chip
 * (flashfs: one log after another, each from a 2 KiB boundary). The same calls for both:
 *
 *  background task: blackboxDevicePoll();
 *  start: blackboxDeviceOpen(); blackboxDeviceBeginLog() until it returns true;
 *  logging: blackboxDeviceWrite(), with blackboxDeviceFlush() every iteration;
 *  end: blackboxDeviceEndLog() until true, then blackboxDeviceFlushForce() until true
 *  or 200 ms have passed.
 *
 * None of them waits for the card or the chip.
 *
 * Flash only: no 16 bytes of 0xFF may fall on a 2 KiB boundary of the chip, or flashfs
 * can take that place for the end of the logs at the next start. A record with a
 * counter or a time in every 16 bytes cannot do it.
 */

#pragma once

#include <stdint.h>
#include <stdbool.h>

/* ARDUINO: the longest single write to an SD card. A header line naming every field is
 * the longest thing a log holds: 285 bytes for BlackboxBBL's 25-field table. A flash
 * chip takes flashfsGetWriteBufferSize(), 511 bytes, at most.
 */
#define BLACKBOX_MAX_WRITE_BYTES 1024

// ARDUINO: the device behind the calls below: one of the two, or NULL (every call then
// refuses). Named by the caller, so that a sketch links only the one it uses.
typedef struct blackboxDeviceVTable_s blackboxDeviceVTable_t;
extern const blackboxDeviceVTable_t blackboxSDCardDevice;
extern const blackboxDeviceVTable_t blackboxFlashDevice;
void blackboxDeviceSelect(const blackboxDeviceVTable_t *device);

/* ARDUINO: the device's background work: afatfs_poll() for a card, the steps of an erase
 * for a flash chip. From a background task, as Betaflight's taskMain() does.
 */
void blackboxDevicePoll(void);

/* ARDUINO: write a whole frame, event or header line, or none of it. False if the log
 * has none of it: no log open, no room, or too long. The result is what BlackboxBBL's
 * frameKept() asks for.
 */
bool blackboxDeviceWrite(const uint8_t *data, uint32_t length);

void blackboxDeviceFlush(void);
bool blackboxDeviceFlushForce(void);
bool blackboxDeviceFlushForceComplete(void);

bool blackboxDeviceOpen(void);

bool blackboxDeviceBeginLog(void);
bool blackboxDeviceEndLog(bool retainLog);

bool isBlackboxDeviceFull(void);
bool isBlackboxDeviceWorking(void);
int32_t blackboxGetLogNumber(void);

/* Erase every log on a flash chip; blackboxDevicePoll() until isBlackboxErased(), or until
 * isBlackboxDeviceWorking() is false: the chip did not finish in time. On the ground: a
 * whole chip takes tens of seconds. ARDUINO: false, and nothing erased, with a
 * log open or on an SD card.
 */
bool blackboxEraseAll(void);
bool isBlackboxErased(void);
