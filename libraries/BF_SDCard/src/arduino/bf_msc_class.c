/*
 * bf_msc_class.c — ST's USB mass-storage class, its memory and its descriptors
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The class (system/Middlewares/ST/STM32_USB_Device_Library/Class/MSC, V2.11.1) is
 * compiled here, unchanged, as the core compiles the device library it belongs to
 * (cores/arduino/stm32/usb/usb_device_core.c). Its files are ST's, under ST's
 * licence.
 *
 * Its one allocation, made when the PC configures the device, is static here. The
 * block buffer in it (bot_data) goes straight to the SD card driver, whose DMA on
 * the H7 needs a 32-byte aligned buffer in AXI SRAM, so the memory is placed to
 * align that member.
 */

/* Bytes per card access: Betaflight's value on the F4 (vcpf4/usbd_conf.h); the core's
 * default (usbd_conf.h) is 8 KB. Before the first include, as it sizes ST's structure.
 */
#define MSC_MEDIA_PACKET 4096U

#include "platform.h"

#include "drivers/usb_msc.h"

#ifdef USE_USB_MSC

#include <stddef.h>

#include "usbd_core.h"
#include "usbd_desc.h"
#include "usbd_msc.h"

// bot_data on a cache line: the DMA of a card transfer owns whole lines
#define MSC_DATA_OFFSET offsetof(USBD_MSC_BOT_HandleTypeDef, bot_data)
#define MSC_PAD ((32U - MSC_DATA_OFFSET % 32U) % 32U)

#ifdef USE_SDCARD_SDIO
DMA_RW_AXI
#else
__attribute__((aligned(32)))
#endif
static uint8_t mscMemory[MSC_PAD + sizeof(USBD_MSC_BOT_HandleTypeDef) + 32U];

_Static_assert(sizeof(((USBD_MSC_BOT_HandleTypeDef *)0)->bot_data) % 32U == 0, "bot_data must end on a cache line");

static USBD_MSC_BOT_HandleTypeDef *mscHandle(void)
{
    return (USBD_MSC_BOT_HandleTypeDef *)(void *)(mscMemory + MSC_PAD);
}

static void *mscStaticAlloc(size_t size)
{
    return size <= sizeof(USBD_MSC_BOT_HandleTypeDef) ? mscHandle() : NULL;
}

#undef USBD_malloc
#undef USBD_free
#define USBD_malloc(size) mscStaticAlloc(size)
#define USBD_free(p) ((void)(p))

#include "system/Middlewares/ST/STM32_USB_Device_Library/Class/MSC/Src/usbd_msc.c"
#include "system/Middlewares/ST/STM32_USB_Device_Library/Class/MSC/Src/usbd_msc_bot.c"
#include "system/Middlewares/ST/STM32_USB_Device_Library/Class/MSC/Src/usbd_msc_data.c"
#include "system/Middlewares/ST/STM32_USB_Device_Library/Class/MSC/Src/usbd_msc_scsi.c"

bool mscEjected(void)
{
    extern USBD_HandleTypeDef mscUsbDevice; // platform/STM32/usb_msc_hal.c
    return mscUsbDevice.pClassData != NULL &&
           *(volatile uint8_t *)&mscHandle()->scsi_medium_state == SCSI_MEDIUM_EJECTED;
}

/* The device descriptor of Betaflight's mass-storage mode (vcp_hal/usbd_desc.c: class in the
 * interface, its own product number); the language, maker and serial number strings are
 * the core's (usbd_desc.c).
 */
#define MSC_USBD_VID 0x0483
#define MSC_USBD_PID 22314

extern uint8_t *USBD_LangIDStrDescriptor(USBD_SpeedTypeDef speed, uint16_t *length);
extern uint8_t *USBD_ManufacturerStrDescriptor(USBD_SpeedTypeDef speed, uint16_t *length);
extern uint8_t *USBD_SerialStrDescriptor(USBD_SpeedTypeDef speed, uint16_t *length);

static uint8_t *mscDeviceDescriptor(USBD_SpeedTypeDef speed, uint16_t *length)
{
    __ALIGN_BEGIN static uint8_t desc[USB_LEN_DEV_DESC] __ALIGN_END = {
        0x12,                       /* bLength */
        USB_DESC_TYPE_DEVICE,       /* bDescriptorType */
        0x00, 0x02,                 /* bcdUSB */
        0x00,                       /* bDeviceClass */
        0x00,                       /* bDeviceSubClass */
        0x00,                       /* bDeviceProtocol */
        USB_MAX_EP0_SIZE,           /* bMaxPacketSize */
        LOBYTE(MSC_USBD_VID), HIBYTE(MSC_USBD_VID),
        LOBYTE(MSC_USBD_PID), HIBYTE(MSC_USBD_PID),
        0x00, 0x02,                 /* bcdDevice rel. 2.00 */
        USBD_IDX_MFC_STR,
        USBD_IDX_PRODUCT_STR,
        USBD_IDX_SERIAL_STR,
        USBD_MAX_NUM_CONFIGURATION
    };
    UNUSED(speed);
    *length = sizeof(desc);
    return desc;
}

// One string for the product, the configuration and the interface
static uint8_t *mscNameDescriptor(USBD_SpeedTypeDef speed, uint16_t *length)
{
    __ALIGN_BEGIN static uint8_t str[64] __ALIGN_END;
    UNUSED(speed);
    USBD_GetString((uint8_t *)"SD card (mass storage)", str, length);
    return str;
}

USBD_DescriptorsTypeDef mscDesc = {
    .GetDeviceDescriptor = mscDeviceDescriptor,
    .GetLangIDStrDescriptor = USBD_LangIDStrDescriptor,
    .GetManufacturerStrDescriptor = USBD_ManufacturerStrDescriptor,
    .GetProductStrDescriptor = mscNameDescriptor,
    .GetSerialStrDescriptor = USBD_SerialStrDescriptor,
    .GetConfigurationStrDescriptor = mscNameDescriptor,
    .GetInterfaceStrDescriptor = mscNameDescriptor,
};

#endif // USE_USB_MSC
