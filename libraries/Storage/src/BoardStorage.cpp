#include "BoardStorage.h"
#include "targets/config/ConfigTypes.h"
#include <SDBlock.h>

// No board configuration auto-detection - configuration is passed from sketch

namespace BoardStorage {
    static Storage boardStorage;
    static bool initialized = false;
    static const char* lastError = nullptr;
    static StorageBackend currentBackend = StorageBackend::NONE; // Default
    static SPIClass* customSPI = nullptr;

    bool begin(const BoardConfig::StorageConfig& config) {
        // Handle NONE backend immediately (regardless of initialization state)
        if (config.backend_type == StorageBackend::NONE) {
            // Reset state for NONE backend
            initialized = false;
            currentBackend = StorageBackend::NONE;
            lastError = "No storage hardware configured";
            return false;
        }

        if (initialized) {
            return true; // Already initialized
        }

        // asyncfatfs is the only file system on such a card; its FREESPAC.E holds
        // the space another FAT stack would write to
        if (config.backend_type == StorageBackend::BF_SDCARD ||
            config.backend_type == StorageBackend::BF_SDCARD_SDMMC) {
            lastError = "BF_SDCARD cards are for the BF_SDCard library, not Storage";
            return false;
        }

        // flashfs takes the whole chip for flight logs
        if (config.backend_type == StorageBackend::BF_FLASH) {
            lastError = "BF_FLASH chips are for the BF_Flash library, not Storage";
            return false;
        }

        // Store the backend type
        currentBackend = config.backend_type;

        if (config.backend_type == StorageBackend::SDFS) {
#if !defined(SPI_SR_TXP)
            if (config.instance == nullptr) {
                lastError = "StorageConfig for SDFS needs its SPI instance";
                return false;
            }
            // Constructed on the first call; one card per program.
            static SDBlockSPI card(config.instance, config.mosi_pin, config.miso_pin,
                                   config.sclk_pin, config.cs_pin);
            const bool ok = boardStorage.beginSD(card, config.freq_hz);
            initialized = ok;
            lastError = ok ? nullptr : boardStorage.getLastError();
            return ok;
#else
            lastError = "SDFS over SPI is not supported on this SPI block";
            return false;
#endif
        }

        if (config.backend_type == StorageBackend::SDFS_SDMMC) {
#if defined(SDBLOCK_HAS_SDMMC)
            static SDBlockSDMMC card;
            const bool ok = boardStorage.beginSD(card, config.freq_hz);
            initialized = ok;
            lastError = ok ? nullptr : boardStorage.getLastError();
            return ok;
#else
            lastError = "SDFS over SDMMC is not supported on this MCU";
            return false;
#endif
        }

        // SPI bus for the LittleFS backend, constructed on the first call. A
        // config without an instance lets spi_init derive it from the pins.
        static SPIClass spi(config.instance, config.mosi_pin, config.miso_pin,
                            config.sclk_pin);
        customSPI = &spi;
        customSPI->begin();

        // Initialize CS pin (like working LittleFS examples)
        pinMode(config.cs_pin, OUTPUT);
        digitalWrite(config.cs_pin, HIGH);
        delay(10); // Wait a bit to make sure flash chip is ready

        // Initialize storage with board-specific configuration
        bool success = boardStorage.begin(
            config.backend_type,
            config.cs_pin,
            config.freq_hz,
            *customSPI
        );

        if (success) {
            initialized = true;
            lastError = nullptr;
        } else {
            lastError = boardStorage.getLastError();
            if (!lastError) {
                lastError = "Unknown storage initialization error";
            }
        }

        return success;
    }

    bool begin() {
        // This version requires explicit configuration passing
        // due to library compilation limitations with preprocessor defines
        lastError = "Use BoardStorage::begin(config) with explicit configuration";
        return false;
    }

    Storage& getStorage() {
        return boardStorage;
    }

    bool isInitialized() {
        return initialized;
    }

    StorageBackend getBackendType() {
        return currentBackend;
    }

    const char* getLastError() {
        return lastError;
    }

    // Cleanup function (not exposed in header for simplicity)
    void cleanup() {
        customSPI = nullptr;
        initialized = false;
        lastError = nullptr;
        currentBackend = StorageBackend::NONE;
    }
}