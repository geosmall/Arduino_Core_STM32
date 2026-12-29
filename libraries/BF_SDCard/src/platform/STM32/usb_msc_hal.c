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
 *
 */

/*
 * ARDUINO: mscStart() of Betaflight's usb_msc_hal.c (commit f97bdbcf5) on this
 * core's USB set-up (cores/arduino/stm32/usb): the pins, the clock, the interrupt
 * and the disconnect pulse come from USBD_Init(). The interrupt keeps the core's
 * priority (3), below the SDMMC's and the SPI DMA's (1): the storage calls below run in
 * it and wait for them. Betaflight's SysTick lines are left out: SysTick already
 * has priority 0 here.
 */

#include <stdint.h>
#include <stdbool.h>

#include "platform.h"

#include "drivers/time.h"
#include "drivers/usb_msc.h"

#if defined(USE_USB_MSC)

#include "usbd_cdc_if.h"
#include "usbd_core.h"
#include "usbd_msc.h"

extern USBD_DescriptorsTypeDef mscDesc; // arduino/bf_msc_class.c

USBD_HandleTypeDef mscUsbDevice;

uint8_t mscStart(USBD_MSC_StorageType *storage)
{
    // ARDUINO: the core has started the serial port before setup(); let the PC see it go
    CDC_deInit();
    delay(100);

    if (USBD_Init(&mscUsbDevice, &mscDesc, 0) != USBD_OK) {
        return 1;
    }

    /** Register class */
    USBD_RegisterClass(&mscUsbDevice, USBD_MSC_CLASS);

    /** Register interface callbacks */
    USBD_MSC_RegisterStorage(&mscUsbDevice, storage);

    mscSetActive();
    USBD_Start(&mscUsbDevice);

    return 0;
}

// ARDUINO: ejecting the drive on the PC restarts the board out of this mode; in
// Betaflight that takes the button or the power. Call it in the main loop.
void mscTask(void)
{
    if (mscEjected()) {
        delay(500); // the PC's last commands
        systemResetFromMsc();
    }
}
#endif
