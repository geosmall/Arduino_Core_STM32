#pragma once

/*
 * sdfs_diskio.h — FatFs disk I/O over an SDBlock card (drive 0).
 */

#include <SDBlock.h>

// Sets the card FatFs drive 0 reads and writes; nullptr detaches it. The
// card must have completed begin().
void sdfs_diskio_attach(SDBlockDevice *card);
SDBlockDevice *sdfs_diskio_card();

// The last card call of the disk layer that failed: FatFs itself reports
// only FR_DISK_ERR. op is 'R' (read), 'W' (write), 'S' (sync), 0 if none
// failed; failures counts every failed call since start.
struct SDFSDiskError {
  char op = 0;
  SDBlockDevice::Result result = SDBlockDevice::Result::Ok;
  uint32_t lba = 0;
  uint32_t count = 0;
  uint32_t failures = 0;
};
const SDFSDiskError &sdfs_diskio_last_error();
