/*
 * bf_flash_dump.cpp — the flash chip's contents sent as checked text lines
 *
 * Copyright (c) 2026 George Small
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The format and the write retry are those of the FlashLog library's dump(), over
 * flashfsReadAbs().
 */

#include <Arduino.h>

#include "BF_Flash.h"

static char *putHex(char *p, uint32_t value, int digits)
{
    for (int i = digits - 1; i >= 0; i--) {
        p[i] = "0123456789ABCDEF"[value & 0xF];
        value >>= 4;
    }
    return p + digits;
}

// CRC-16/CCITT-FALSE
static uint16_t crc16(const uint8_t *data, uint32_t len)
{
    uint16_t crc = 0xFFFF;
    while (len--) {
        crc ^= uint16_t(*data++) << 8;
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc & 0x8000) ? uint16_t((crc << 1) ^ 0x1021) : uint16_t(crc << 1);
        }
    }
    return crc;
}

// CRC-32 (IEEE, as zlib's), continued from crc
static uint32_t crc32(const uint8_t *data, uint32_t len, uint32_t crc)
{
    crc = ~crc;
    while (len--) {
        crc ^= *data++;
        for (int bit = 0; bit < 8; bit++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
        }
    }
    return ~crc;
}

// The whole line, or false once `out` has taken nothing for BF_FLASH_DUMP_STALL_MS: USB
// CDC takes part of a write when the PC holds it up
static bool writeAll(Print &out, const char *line, size_t len)
{
    uint32_t lastMs = millis();
    while (len > 0) {
        const size_t written = out.write(reinterpret_cast<const uint8_t *>(line), len);
        if (written > 0) {
            line += written;
            len -= written;
            lastMs = millis();
        } else if (millis() - lastMs > BF_FLASH_DUMP_STALL_MS) {
            return false;
        }
    }
    return true;
}

bool bfFlashDump(Print &out, uint32_t start, uint32_t len)
{
    static DMA_DATA_ZERO_INIT uint8_t data[32];
    char line[2 + 6 + 1 + 2 * sizeof(data) + 1 + 4 + 1];
    char *p = line;

    if (!flashfsIsReady() || start > flashfsGetSize() || len > flashfsGetSize() - start) {
        return false;
    }

    *p++ = 'B';
    *p++ = ' ';
    p = putHex(p, start, 6);
    *p++ = ' ';
    p = putHex(p, len, 6);
    *p++ = '\n';
    if (!writeAll(out, line, p - line)) {
        return false;
    }

    uint32_t crc = 0;
    for (uint32_t done = 0; done < len;) {
        const uint32_t n = len - done < sizeof(data) ? len - done : sizeof(data);
        const bool ok = flashfsReadAbs(start + done, data, n) == int(n);
        p = line;
        *p++ = ok ? 'D' : 'X';
        *p++ = ' ';
        p = putHex(p, start + done, 6);
        if (ok) {
            *p++ = ' ';
            for (uint32_t i = 0; i < n; i++) {
                p = putHex(p, data[i], 2);
            }
            *p++ = ' ';
            p = putHex(p, crc16(data, n), 4);
        }
        *p++ = '\n';
        if (!writeAll(out, line, p - line) || !ok) {
            return false;
        }
        crc = crc32(data, n, crc);
        done += n;
    }

    p = line;
    *p++ = 'E';
    *p++ = ' ';
    p = putHex(p, len, 6);
    *p++ = ' ';
    p = putHex(p, crc, 8);
    *p++ = '\n';
    return writeAll(out, line, p - line);
}
