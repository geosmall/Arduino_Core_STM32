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
 * ARDUINO: the SD card functions of Betaflight's blackbox_io.c (commit f97bdbcf5).
 * Its device switch, the serial, flash and virtual devices, and the header byte
 * budget (blackboxReplenishHeaderBudget(), blackboxDeviceReserveBufferSpace()) are
 * not carried. blackboxDeviceWrite() replaces blackboxWrite() and
 * blackboxWriteString(), which ignore bytes the filesystem did not take.
 */

#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "platform.h"

#include "blackbox_io.h"

#include "common/maths.h"

#include "drivers/sdcard.h"

#include "io/asyncfatfs/asyncfatfs.h"

static struct {
    afatfsFilePtr_t logFile;
    afatfsFilePtr_t logDirectory;
    afatfsFinder_t logDirectoryFinder;
    int32_t largestLogFileNumber;

    enum {
        BLACKBOX_SDCARD_INITIAL,
        BLACKBOX_SDCARD_WAITING,
        BLACKBOX_SDCARD_ENUMERATE_FILES,
        BLACKBOX_SDCARD_CHANGE_INTO_LOG_DIRECTORY,
        BLACKBOX_SDCARD_READY_TO_CREATE_LOG,
        BLACKBOX_SDCARD_READY_TO_LOG
    } state;
} blackboxSDCard;

#define LOGFILE_PREFIX "LOG"
#define LOGFILE_SUFFIX "BFL"

/* ARDUINO: the end of the last write, where asyncfatfs took only the start of it
 * (the cache had no sector free, or the file was busy moving to its next cluster).
 */
static uint8_t blackboxTail[BLACKBOX_MAX_WRITE_BYTES];
static uint32_t blackboxTailStart;
static uint32_t blackboxTailLength;

// ARDUINO: writes what asyncfatfs takes of the tail; true when none is left
static bool blackboxWriteTail(void)
{
    if (blackboxTailLength) {
        const uint32_t written = afatfs_fwrite(blackboxSDCard.logFile, blackboxTail + blackboxTailStart, blackboxTailLength);
        blackboxTailStart += written;
        blackboxTailLength -= written;
    }

    return blackboxTailLength == 0;
}

/**
 * ARDUINO: write a whole frame, event or header line to the log, or none of it.
 *
 * Returns true if the log has it: every byte is in asyncfatfs, or its first bytes are and the rest is kept here and
 * goes before anything else. Returns false if none of it was written: no log open, asyncfatfs had no room, the last
 * write is not complete yet, or length is over BLACKBOX_MAX_WRITE_BYTES. So the log never holds part of a write with
 * another after it, and the result is what BlackboxBBL's frameKept() asks for.
 */
bool blackboxDeviceWrite(const uint8_t *data, uint32_t length)
{
    if (!blackboxSDCard.logFile || length == 0 || length > BLACKBOX_MAX_WRITE_BYTES || !blackboxWriteTail()) {
        return false;
    }

    const uint32_t written = afatfs_fwrite(blackboxSDCard.logFile, data, length);

    if (written == 0) {
        return false;
    }

    blackboxTailStart = 0;
    blackboxTailLength = length - written;
    memcpy(blackboxTail, data + written, blackboxTailLength);

    return true;
}

/**
 * If there is data waiting to be written to the blackbox device, attempt to write (a portion of) that now.
 *
 * Intended to be called regularly for the blackbox device to perform housekeeping.
 */
void blackboxDeviceFlush(void)
{
    // ARDUINO: the SD card has nothing to do here in Betaflight
    blackboxWriteTail();
}

/**
 * If there is data waiting to be written to the blackbox device, attempt to write (a portion of) that now.
 *
 * Returns true if all data has been written to the device.
 */
bool blackboxDeviceFlushForce(void)
{
    // ARDUINO: with no log open the tail is empty
    if (!blackboxWriteTail()) {
        return false;
    }

    // SD card will flush itself without us calling it, but we need to call flush manually in order to check
    // if it's done yet or not!
    // However the "flush" only queues one dirty sector each time and the process is asynchronous. So after
    // the last dirty sector is queued the flush returns true even though the sector may not actually have
    // been physically written to the SD card yet.
    return afatfs_flush();
}

// Flush the blackbox device and only return true if sync is actually complete.
// Primarily to ensure the async operations of SD card sector writes complete thus freeing the cache entries.
bool blackboxDeviceFlushForceComplete(void)
{
    if (blackboxTailLength == 0 && afatfs_sectorCacheInSync()) { // ARDUINO: the tail
        return true;
    } else {
        blackboxDeviceFlushForce();
        return false;
    }
}

/**
 * Attempt to open the logging device. Returns true if successful.
 */
bool blackboxDeviceOpen(void)
{
    if (afatfs_getFilesystemState() == AFATFS_FILESYSTEM_STATE_FATAL || afatfs_getFilesystemState() == AFATFS_FILESYSTEM_STATE_UNKNOWN || afatfs_isFull()) {
        return false;
    }

    return true;
}

static void blackboxLogDirCreated(afatfsFilePtr_t directory)
{
    if (directory) {
        blackboxSDCard.logDirectory = directory;

        afatfs_findFirst(blackboxSDCard.logDirectory, &blackboxSDCard.logDirectoryFinder);

        blackboxSDCard.state = BLACKBOX_SDCARD_ENUMERATE_FILES;
    } else {
        // Retry
        blackboxSDCard.state = BLACKBOX_SDCARD_INITIAL;
    }
}

static void blackboxLogFileCreated(afatfsFilePtr_t file)
{
    if (file) {
        blackboxSDCard.logFile = file;
        blackboxTailLength = 0; // ARDUINO: see blackboxDeviceWrite()

        blackboxSDCard.largestLogFileNumber++;

        blackboxSDCard.state = BLACKBOX_SDCARD_READY_TO_LOG;
    } else {
        // Retry
        blackboxSDCard.state = BLACKBOX_SDCARD_READY_TO_CREATE_LOG;
    }
}

static void blackboxCreateLogFile(void)
{
    int32_t remainder = blackboxSDCard.largestLogFileNumber + 1;

    char filename[] = LOGFILE_PREFIX "00000." LOGFILE_SUFFIX;

    for (int i = 7; i >= 3; i--) {
        filename[i] = (remainder % 10) + '0';
        remainder /= 10;
    }

    blackboxSDCard.state = BLACKBOX_SDCARD_WAITING;

    afatfs_fopen(filename, "as", blackboxLogFileCreated);
}

/**
 * Begin a new log on the SDCard.
 *
 * Keep calling until the function returns true (open is complete).
 */
static bool blackboxSDCardBeginLog(void)
{
    fatDirectoryEntry_t *directoryEntry;

    doMore:
    switch (blackboxSDCard.state) {
    case BLACKBOX_SDCARD_INITIAL:
        if (afatfs_getFilesystemState() == AFATFS_FILESYSTEM_STATE_READY) {
            blackboxSDCard.state = BLACKBOX_SDCARD_WAITING;

            afatfs_mkdir("logs", blackboxLogDirCreated);
        }
        break;

    case BLACKBOX_SDCARD_WAITING:
        // Waiting for directory entry to be created
        break;

    case BLACKBOX_SDCARD_ENUMERATE_FILES:
        while (afatfs_findNext(blackboxSDCard.logDirectory, &blackboxSDCard.logDirectoryFinder, &directoryEntry) == AFATFS_OPERATION_SUCCESS) {
            if (directoryEntry && !fat_isDirectoryEntryTerminator(directoryEntry)) {
                // If this is a log file, parse the log number from the filename
                if (strncmp(directoryEntry->filename, LOGFILE_PREFIX, strlen(LOGFILE_PREFIX)) == 0
                    && strncmp(directoryEntry->filename + 8, LOGFILE_SUFFIX, strlen(LOGFILE_SUFFIX)) == 0) {
                    char logSequenceNumberString[6];

                    memcpy(logSequenceNumberString, directoryEntry->filename + 3, 5);
                    logSequenceNumberString[5] = '\0';

                    blackboxSDCard.largestLogFileNumber = MAX((int32_t)atoi(logSequenceNumberString), blackboxSDCard.largestLogFileNumber);
                }
            } else {
                // We're done checking all the files on the card, now we can create a new log file
                afatfs_findLast(blackboxSDCard.logDirectory);

                blackboxSDCard.state = BLACKBOX_SDCARD_CHANGE_INTO_LOG_DIRECTORY;
                goto doMore;
            }
        }
        break;

    case BLACKBOX_SDCARD_CHANGE_INTO_LOG_DIRECTORY:
        // Change into the log directory:
        if (afatfs_chdir(blackboxSDCard.logDirectory)) {
            // We no longer need our open handle on the log directory
            afatfs_fclose(blackboxSDCard.logDirectory, NULL);
            blackboxSDCard.logDirectory = NULL;

            blackboxSDCard.state = BLACKBOX_SDCARD_READY_TO_CREATE_LOG;
            goto doMore;
        }
        break;

    case BLACKBOX_SDCARD_READY_TO_CREATE_LOG:
        blackboxCreateLogFile();
        break;

    case BLACKBOX_SDCARD_READY_TO_LOG:
        return true; // Log has been created!
    }

    // Not finished init yet
    return false;
}

/**
 * Begin a new log (for devices which support separations between the logs of multiple flights).
 *
 * Keep calling until the function returns true (open is complete).
 */
bool blackboxDeviceBeginLog(void)
{
    return blackboxSDCardBeginLog();
}

/**
 * Terminate the current log (for devices which support separations between the logs of multiple flights).
 *
 * retainLog - Pass true if the log should be kept, or false if the log should be discarded (if supported).
 *
 * Keep calling until this returns true
 */
bool blackboxDeviceEndLog(bool retainLog)
{
    // ARDUINO: the tail goes first, unless it never can (card full or failed)
    if (retainLog && !isBlackboxDeviceFull() && isBlackboxDeviceWorking() && !blackboxWriteTail()) {
        return false;
    }

    // Keep retrying until the close operation queues
    if (
        (retainLog && afatfs_fclose(blackboxSDCard.logFile, NULL))
        || (!retainLog && afatfs_funlink(blackboxSDCard.logFile, NULL))
    ) {
        // Don't bother waiting the for the close to complete, it's queued now and will complete eventually
        blackboxSDCard.logFile = NULL;
        blackboxSDCard.state = BLACKBOX_SDCARD_READY_TO_CREATE_LOG;
        blackboxTailLength = 0; // ARDUINO
        return true;
    }
    return false;
}

bool isBlackboxDeviceFull(void)
{
    return afatfs_isFull();
}

bool isBlackboxDeviceWorking(void)
{
    return sdcard_isInserted() && sdcard_isFunctional() && (afatfs_getFilesystemState() == AFATFS_FILESYSTEM_STATE_READY);
}

int32_t blackboxGetLogNumber(void)
{
    return blackboxSDCard.largestLogFileNumber;
}
