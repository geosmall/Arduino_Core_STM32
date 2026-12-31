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
 * ARDUINO: the flash cases of Betaflight's blackbox_io.c (commit f97bdbcf5), on flashfs,
 * as one device of blackbox_io.c's table. Unlike Betaflight's:
 *  - a write goes in whole or is refused; flashfs overwrites its queue when it is full
 *  - ending a log waits until everything is written, then does blackboxDeviceClose()'s
 *    part, moving to the next 2 KiB boundary: the same calls then serve the SD card. After
 *    200 ms, Betaflight's limit for it (blackbox.c), the chip is taken not to answer: the
 *    log ends, and the next one cannot start until the rest has been written
 *  - "working" is whether there is a chip and it answers; Betaflight's flashfsIsReady()
 *    is false through every page program
 */

#include "platform.h"

#include "blackbox_io_impl.h"

#include "drivers/flash/flash.h"
#include "drivers/time.h"
#include "io/flashfs.h"

static struct {
    bool logOpen;
    bool full;         // a write did not fit before the end of the chip
    uint32_t position; // where the next write goes on the chip
    bool ending;       // blackboxDeviceEndLog() is waiting for the last writes, since endMs
    uint32_t endMs;
    bool unfinished;   // the last log ended with writes still queued
} blackboxFlash;

static bool blackboxFlashWrite(const uint8_t *data, uint32_t length)
{
    if (!blackboxFlash.logOpen || blackboxFlash.full || length == 0 || length > flashfsGetWriteBufferSize()) {
        return false;
    }

    if (length > flashfsGetSize() - blackboxFlash.position) {
        blackboxFlash.full = true;
        return false;
    }

    if (length > flashfsGetWriteBufferFreeSpace()) {
        // As Betaflight's blackboxDeviceReserveBufferSpace(): make room for the next try
        flashfsFlushAsync(true);
        return false;
    }

    flashfsWrite(data, length, false);
    blackboxFlash.position += length;

    return true;
}

static void blackboxFlashFlush(void)
{
    /*
     * This is our only output device which requires us to call flush() in order for it to write anything. The other
     * devices will progressively write in the background without Blackbox calling anything.
     */

    // One transfer an iteration: the chip's status, or once it is known to be ready the write.
    // Both in one took up to 35 us of a frame on a 168 MHz G4
    if (flashfsGetWriteBufferSize() - flashfsGetWriteBufferFreeSpace() < FLASHFS_WRITE_BUFFER_AUTO_FLUSH_LEN) {
        return;
    }
    if (flashIsKnownReady()) {
        flashfsFlushAsync(false);
    } else {
        flashIsReady();
    }
}

static bool blackboxFlashFlushForce(void)
{
    return flashfsFlushAsync(true);
}

static bool blackboxFlashIsFull(void)
{
    return blackboxFlash.full || flashfsIsEOF();
}

static bool blackboxFlashOpen(void)
{
    return flashfsIsSupported() && !blackboxFlashIsFull();
}

static bool blackboxFlashBeginLog(void)
{
    if (blackboxFlash.logOpen) {
        return true;
    }

    // Not ready: no chip, an erase, or the last log's end still being programmed
    if (!flashfsIsReady() || blackboxFlashIsFull()) {
        return false;
    }

    // The chip answers again: the end of that log first
    if (blackboxFlash.unfinished) {
        if (!flashfsFlushAsync(true)) {
            return false;
        }
        flashfsClose();
        blackboxFlash.unfinished = false;
    }

    blackboxFlash.position = flashfsGetOffset();
    blackboxFlash.logOpen = true;

    return true;
}

// A log on flash is always kept, as in Betaflight
static bool blackboxFlashEndLog(bool retainLog)
{
    (void)retainLog;

    if (blackboxFlash.logOpen) {
        if (!blackboxFlash.ending) {
            blackboxFlash.ending = true;
            blackboxFlash.endMs = millis();
        }

        if (flashfsFlushAsync(true)) {
            flashfsClose();
        } else if (millis() - blackboxFlash.endMs > 200) {
            blackboxFlash.unfinished = true;
        } else {
            return false;
        }

        blackboxFlash.ending = false;
        blackboxFlash.logOpen = false;
    }

    return true;
}

static bool blackboxFlashIsWorking(void)
{
    return flashfsIsSupported() && !flashHasFailed() && !blackboxFlash.unfinished;
}

// Betaflight numbers no logs on flash
static int32_t blackboxFlashGetLogNumber(void)
{
    return -1;
}

static bool blackboxFlashEraseAll(void)
{
    // flashfsIsReady(): an erase under way, or the last log's end still being programmed
    if (blackboxFlash.logOpen || !flashfsIsReady()) {
        return false;
    }

    flashfsEraseCompletely();
    blackboxFlash.full = false;
    blackboxFlash.unfinished = false;

    return true;
}

const blackboxDeviceVTable_t blackboxFlashDevice = {
    .poll = flashfsEraseAsync,
    .write = blackboxFlashWrite,
    .flush = blackboxFlashFlush,
    .flushForce = blackboxFlashFlushForce,
    .flushForceComplete = blackboxFlashFlushForce,
    .open = blackboxFlashOpen,
    .beginLog = blackboxFlashBeginLog,
    .endLog = blackboxFlashEndLog,
    .isFull = blackboxFlashIsFull,
    .isWorking = blackboxFlashIsWorking,
    .getLogNumber = blackboxFlashGetLogNumber,
    .eraseAll = blackboxFlashEraseAll,
    .isErased = flashfsIsReady,
};
