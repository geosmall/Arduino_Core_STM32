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
 * ARDUINO: the request and the reset of Betaflight's usb_msc_common.c (commit
 * f97bdbcf5). Not carried: the button, the activity LED and the RTC kept for file
 * times. The request is kept in an RTC backup register, as Betaflight's
 * persistent object is.
 */

#include <stdint.h>
#include <stdbool.h>

#include "platform.h"

#include "drivers/time.h"
#include "drivers/usb_msc.h"

#if defined(USE_USB_MSC)

#include "backup.h"

// ARDUINO: free in this core (backup.h, bootloader.c, recovery_net.h use DR1, 4, 5, 8, 10)
#ifndef MSC_REQUEST_BKP_INDEX
#define MSC_REQUEST_BKP_INDEX LL_RTC_BKP_DR6
#endif
#define RESET_MSC_REQUEST 0x4D534352u // "MSCR"
#define RESET_NONE 0u

static uint32_t lastActiveTimeMs = 0;

static void resetReasonOpen(void)
{
    enableBackupDomain();
    // ARDUINO: enableBackupDomain() leaves the registers' bus clock off on the F7 and H7
#if defined(RCC_APB4ENR_RTCAPBEN)
    RCC->APB4ENR |= RCC_APB4ENR_RTCAPBEN;
    (void)RCC->APB4ENR;
#elif defined(RCC_APB1ENR_RTCAPBEN)
    RCC->APB1ENR |= RCC_APB1ENR_RTCAPBEN;
    (void)RCC->APB1ENR;
#endif
}

static void resetReasonWrite(uint32_t value)
{
    resetReasonOpen();
    setBackupRegister(MSC_REQUEST_BKP_INDEX, value);
}

bool mscCheckBootAndReset(void)
{
    static bool firstCheck = true;
    static bool mscMode;

    if (firstCheck) {
        firstCheck = false; // ARDUINO: read once, whatever the answer
        // Cache the bootup value of RESET_MSC_REQUEST
        resetReasonOpen();
        if (getBackupRegister(MSC_REQUEST_BKP_INDEX) == RESET_MSC_REQUEST) {
            mscMode = true;
            // Ensure the next reset is to the configurator as the H7 processor retains the RTC value so
            // a brief interruption of power is not enough to switch out of MSC mode
            resetReasonWrite(RESET_NONE);
        }
    }

    return mscMode;
}

void mscSetActive(void)
{
    lastActiveTimeMs = millis();
}

uint32_t mscIdleMs(void)
{
    return millis() - lastActiveTimeMs;
}

void systemResetToMsc(void)
{
    resetReasonWrite(RESET_MSC_REQUEST);
    __disable_irq();
    NVIC_SystemReset();
}

void systemResetFromMsc(void)
{
    resetReasonWrite(RESET_NONE);
    __disable_irq();
    NVIC_SystemReset();
}

#endif
