#pragma once

/*
 * SDBlockDevice.h — the interface of an SD card block device, implemented by
 * the back ends SDBlockSPI and SDBlockSDMMC and used by SDFS and SDLog
 * (PROVISIONAL INTERFACE: may change until the SD log writer's craft bench
 * passes).
 *
 * TWO KINDS OF CALL.
 * - Waiting calls, for use while disarmed: begin(), readBlocks(),
 *   writeBlocks(), sync(). Each wait is bounded by a timeout, and yield() is
 *   called between transfers (a sketch may feed a watchdog there).
 * - Stream calls, for use in flight: streamOpen(), submit(), step(),
 *   streamClose(). None of them waits on the card. Each makes bounded
 *   progress; step() and streamOpen() return Busy when the card holds busy.
 *
 * STREAM. streamOpen(lba, count) starts a run of up to count blocks at lba.
 * Blocks go through the back end's own block buffer: when blockFree(), the
 * caller fills block() with BLOCK_SIZE bytes and calls submit(). The caller
 * calls step() once per frame; each call makes one bounded action. A
 * submitted block is on its way to the card, and may still be in the back
 * end's buffer, until the stream is closed and idle(). streamClose() is
 * accepted only while blockFree(); submitted blocks are then sent by later
 * step() calls and the stream is closed when streaming() is false.
 *
 * STREAM FAULTS AND RECOVERY. In a stream, a busy that a step() finds still
 * on STREAM_BUSY_TIMEOUT_US after it began, or a failed transfer, is a stream
 * fault. A step that comes late (the caller did not call step() for a while)
 * and finds the busy over is not. After a stream fault the back end recovers
 * in later step() calls, each one bounded (blockFree() false, step() Busy
 * meanwhile): it stops the card's write and waits until the card reports
 * itself ready. Then the data that may not be on the card is sent again (a
 * fault before the card took the data: the blocks are still in the back
 * end's buffer); data the card took (a fault in its busy afterwards) is not
 * sent again, and if the card then reports a write error those blocks count
 * in lostBlocks(). A failed recovery is another stream fault.
 * MAX_STREAM_FAILURES stream faults in a row (a transfer that completes with
 * no fault, a resend included, ends a row) fault the device: every call then returns the fault
 * until begin() is called again.
 *
 * TEST HOOK. Built with SDBLOCK_FAULT_INJECTION defined, injectFault() makes
 * the back end act as if a stream fault happened at a chosen block. Not for
 * flight builds.
 *
 * Objects are the caller's, static; nothing is deleted through this class.
 */

#include <Arduino.h>

class SDBlockDevice {
public:
  enum class Result : uint8_t {
    Ok,
    Busy,            // the card holds busy; try again on a later call
    NotReady,        // begin() not completed
    NoCard,          // no card answered
    UnsupportedCard, // not an SDv2 card, or SDSC (byte addressed)
    BadArgument,     // range outside the card, a zero count, a bad clock or buffer
    BadState,        // call not valid in the stream's current state
    StreamOpen,      // a waiting call while a stream is open
    CommandError,    // error bits in the card's response, or no response
    ReadError,       // data read failed
    WriteError,      // data write failed or refused by the card
    Timeout,         // a bounded wait expired
  };

  static constexpr uint32_t BLOCK_SIZE = 512;
  // Default-speed SD bus limit (SPI mode and 4-bit mode at 3.3 V).
  static constexpr uint32_t MAX_CLOCK_HZ = 25000000;
  // Longest card busy accepted by the waiting calls (made while not
  // logging): the SD Physical Layer spec bounds a write busy at 250 ms for
  // SDHC and 500 ms for SDXC after CMD12, and recommends hosts allow more
  // than 500 ms. Also the SDMMC's hardware data timer.
  static constexpr uint32_t BUSY_TIMEOUT_US = 500000;
  // Longest card busy accepted in a stream (in flight), as Betaflight's
  // write timeout: a card that holds busy longer faults the stream.
  static constexpr uint32_t STREAM_BUSY_TIMEOUT_US = 250000;
  // Stream faults in a row that fault the device, as Betaflight's and INav's
  // limit of consecutive card failures.
  static constexpr uint32_t MAX_STREAM_FAILURES = 8;

  // Card initialisation, then the clock set to at most
  // min(clock_hz, MAX_CLOCK_HZ) and the card's size read. Clears a fault.
  virtual Result begin(uint32_t clock_hz) = 0;

  virtual bool ready() const = 0;
  virtual uint32_t blockCount() const = 0;
  // Allocation unit from the SD status (ACMD13), in blocks; 0 if not read.
  virtual uint32_t auBlocks() const = 0;
  virtual uint32_t clockHz() const = 0;
  virtual Result fault() const = 0;

  // --- Waiting calls (disarmed) --------------------------------------------
  virtual Result readBlocks(uint32_t lba, uint8_t *dst, uint32_t n) = 0;
  virtual Result writeBlocks(uint32_t lba, const uint8_t *src, uint32_t n) = 0;
  // Waits until the card is not busy, up to timeout_us.
  virtual Result sync(uint32_t timeout_us) = 0;

  // --- Stream calls (in flight; none waits on the card) --------------------
  virtual Result streamOpen(uint32_t lba, uint32_t count) = 0;
  // Where the next block goes. Fill it only while blockFree().
  virtual uint8_t *block() = 0;
  virtual bool blockFree() const = 0;
  // Takes block() as the next block of the stream.
  virtual Result submit() = 0;
  // One bounded action. Ok when it made progress or had nothing to do, Busy
  // while the card works, or the fault.
  virtual Result step() = 0;
  // Ends the stream after the blocks submitted. BadState unless blockFree().
  virtual Result streamClose() = 0;

  virtual bool streaming() const = 0;
  // No stream open and the card seen ready after the last write.
  virtual bool idle() const = 0;
  // Blocks of the stream sent to the card.
  virtual uint32_t blocksWritten() const = 0;
  // Longest time the card held up a stream, in microseconds, since begin()
  // or resetBusyMax(), as seen by step(). What it covers is per back end.
  virtual uint32_t busyMaxUs() const = 0;
  virtual void resetBusyMax() = 0;

  // Stream faults recovered since begin(); the last stream fault's result
  // (Ok if none); blocks the card took and then reported a write error for
  // (not sent again: their data may be missing). See STREAM FAULTS.
  virtual uint32_t recoveries() const = 0;
  virtual Result lastStreamFault() const = 0;
  virtual uint32_t lostBlocks() const = 0;
  // A recovery is under way.
  virtual bool recovering() const = 0;
  // Recoveries that re-initialised the card, since begin().
  virtual uint32_t reinits() const = 0;

#if defined(SDBLOCK_FAULT_INJECTION)
  // Acts as if a stream fault r happened in the transfer of block at_block
  // (counted from the stream's start): before the card took its data, or
  // (after_data) in the card's busy after it. With reset_card (after_data
  // only) the card is really reset first (its busy waited out, any CMD25
  // stopped, CMD0, waiting calls), so the recovery meets a card that must
  // be initialised again. One fault per call.
  virtual void injectFault(Result r, uint32_t at_block, bool after_data,
                           bool reset_card = false) = 0;
#endif

protected:
  ~SDBlockDevice() = default;
};
