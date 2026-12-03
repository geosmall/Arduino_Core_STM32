#pragma once

/*
 * SDBlock.h — SD card block device, polled SPI back end (PROVISIONAL
 * INTERFACE: may change until the SD log writer's craft bench passes).
 *
 * Cards: SDHC/SDXC (CSD version 2, block addressed) in SPI mode. A
 * byte-addressed SDSC card is refused at begin() (UnsupportedCard).
 *
 * The calls and their rules are SDBlockDevice's (SDBlockDevice.h); this file
 * is the SPI back end, and includes the SDMMC one (SDBlockSDMMC.h).
 *
 * STREAM. streamOpen(lba, count) sends ACMD23 (pre-erase count) and CMD25.
 * Blocks then go through the back end's own block buffer, one at a time:
 * when blockFree(), the caller fills block() with BLOCK_SIZE bytes and calls
 * submit(). Each step() makes one write step:
 *   1. if the card was left busy, a one-byte busy check; still busy: Busy;
 *   2. otherwise, if a block is submitted, at most one piece of it
 *      (pieceBytes() bytes, 48 unless setPieceBytes() changed it; the last
 *      piece of a block is shorter). A block's first piece carries the start token, its last
 *      the CRC and the data response read, after which the card is busy and
 *      the buffer is free for the next block;
 *   3. otherwise, if streamClose() was called, the stop token; the card is
 *      then busy until a later step() sees it ready, and the stream is
 *      closed.
 * Chip select is held low from streamOpen() to the stop token. The caller
 * calls step() once per frame; the step's worst case is one piece plus one
 * byte (two after a step that comes past STREAM_BUSY_TIMEOUT_US: the first
 * byte after a pause shows the busy level from before it).
 *
 * STREAM FAULTS (SDBlockDevice.h): a busy longer than STREAM_BUSY_TIMEOUT_US
 * (a step that comes late and finds the card ready is not one) or a rejected
 * data response. An SPI flag wait at its spin limit, in any call, faults the
 * device at once: the SPI block itself is stuck. Every call then returns the
 * fault until begin() is called again. Errors of the waiting calls are
 * returned without a fault.
 *
 * RECOVERY. One byte per step(), so a step stays within one piece even at
 * the 400 kHz init clock: the card's busy waited out (one byte per poll);
 * the stop token if the card may be inside CMD25, and its busy; chip select
 * cycled; CMD13 (SEND_STATUS, R2) sent a byte at a time, R1 polled, the
 * status byte read; then ACMD23 + CMD25 reopen the stream at the block that
 * may be missing, each command a byte at a time. Each step's wait is bounded
 * by STREAM_BUSY_TIMEOUT_US, each command by its R1 window. A block whose
 * data response was rejected is in the buffer and is sent again; a block
 * whose data response was accepted (a fault in its busy) is not, and counts
 * as lost if the status byte reports a write error.
 *
 * RE-INITIALISATION. A recovery that fails (a step past its time, no R1, an
 * error), or a card that reports itself idle, makes the next recovery
 * re-initialise the card as begin() does, one byte per step at the 400 kHz
 * init clock: 80 clocks with chip select high, CMD0, CMD8, ACMD41 until
 * ready (up to 1 s), CMD58; then the stream clock, with CMD6 again (its
 * 64-byte status a byte per step) if the card ran in high-speed mode; then
 * the reopen as above. CMD0 may destroy data being programmed (SD spec 4.3):
 * a block the card took and had not confirmed counts as lost.
 *
 * Only whole blocks are written: streamClose() is refused with a block
 * partly sent or submitted and not sent; the caller pads its last block.
 * Waiting calls are refused (StreamOpen) while a stream is open.
 *
 * CLOCK. A request up to MAX_CLOCK_HZ (25 MHz) stays in the card's default
 * speed. A higher one asks the card for its high-speed mode (CMD6) in
 * begin(), and runs at up to HIGH_SPEED_CLOCK_HZ if the card accepts; if it
 * does not, the clock stays at 25 MHz or below (highSpeed() false).
 *
 * The bus is assumed dedicated to the card (chip select stays low through a
 * stream). Static allocation only.
 *
 * Supported SPI blocks: STM32F4, F7, G4 (TXE/RXNE flags). On a part with the
 * H7-class SPI (TXP/RXP/EOT) this back end is not built.
 */

#include <Arduino.h>
#include "SDBlockDevice.h"
#include "SDBlockSDMMC.h"

#if !defined(SPI_SR_TXP)
#include <SPI.h>

class SDBlockSPI final : public SDBlockDevice {
public:
  static constexpr uint32_t PIECE_BYTES = 48;
  static constexpr uint32_t MIN_PIECE_BYTES = 8;
  static constexpr uint32_t INIT_CLOCK_HZ = 400000;
  static constexpr uint32_t HIGH_SPEED_CLOCK_HZ = 50000000;

  SDBlockSPI(SPI_TypeDef *instance, Pin mosi, Pin miso, Pin sclk, Pin cs);

  // Card initialisation at INIT_CLOCK_HZ, then the clock set (see CLOCK) and
  // the CSD read for the block count.
  // Clears a fault. A card this object left inside a stream is first given
  // the rest of its block (0xFF) and the stop token, then reset by CMD0; the
  // same is tried for any card that does not answer CMD0.
  Result begin(uint32_t clock_hz) override;

  bool ready() const override { return _ready; }
  uint32_t blockCount() const override { return _blocks; }
  // Allocation unit from the SD status (ACMD13), in blocks; 0 if not read.
  uint32_t auBlocks() const override { return _au_blocks; }
  uint32_t clockHz() const override { return _clock_hz; }
  // The card is in high-speed mode (CMD6).
  bool highSpeed() const { return _high_speed; }
  uint32_t pieceBytes() const { return _piece; }
  // Piece size, MIN_PIECE_BYTES to PIECE_BYTES: a smaller piece shortens
  // step() on a slow SPI clock and lowers the stream's rate (one piece per
  // step()). BadState in a stream, BadArgument out of range.
  Result setPieceBytes(uint32_t bytes);
  Result fault() const override { return _fault; }
  // The last command sent and its R1 (0xFF: none), for diagnosing a failure.
  uint8_t lastCommand() const { return _last_cmd; }
  uint8_t lastR1() const { return _last_r1; }
  // CMD0 attempts the last begin() made (1-7; the third is preceded by a
  // block's worth of 0xFF and a stop token, the fourth to seventh by 1 ms).
  uint8_t beginAttempts() const { return _begin_attempts; }

  // --- Waiting calls (disarmed) --------------------------------------------

  // Reads n blocks from lba (CMD17 per block).
  Result readBlocks(uint32_t lba, uint8_t *dst, uint32_t n) override;

  // Writes n blocks at lba: CMD24 for one, ACMD23 + CMD25 for more; each
  // block's busy waited out.
  Result writeBlocks(uint32_t lba, const uint8_t *src, uint32_t n) override;

  // Waits until the card is not busy, up to timeout_us.
  Result sync(uint32_t timeout_us) override;

  // --- Stream calls (in flight; none waits on the card) --------------------

  // ACMD23(count) + CMD25(lba). Busy if the card is busy; the caller tries
  // again. count is the pre-erase count: fewer blocks may be written.
  Result streamOpen(uint32_t lba, uint32_t count) override;

  // The back end's block buffer. Fill it only while blockFree().
  uint8_t *block() override { return _buf; }
  bool blockFree() const override { return !_submitted && _rec == Rec::None; }

  // Marks block() as holding the next block of the stream.
  Result submit() override;

  // One write step; see STREAM. Ok when it made progress or had nothing to
  // do, Busy while the card holds busy, or the fault.
  Result step() override;

  // Requests the stop token, sent by a later step() once the last block is
  // out and the card is ready. BadState with a block submitted or part sent.
  Result streamClose() override;

  bool streaming() const override { return _state != State::Idle; }
  // No stream open and the card seen ready after the last write.
  bool idle() const override { return _state == State::Idle && !_card_busy; }
  uint32_t blocksWritten() const override { return _blocks_written; }
  // Longest busy seen by step() since begin() or resetBusyMax().
  uint32_t busyMaxUs() const override { return _busy_max_us; }
  void resetBusyMax() override { _busy_max_us = 0; }

  uint32_t recoveries() const override { return _recoveries; }
  Result lastStreamFault() const override { return _last_stream_fault; }
  uint32_t lostBlocks() const override { return _lost_blocks; }
  bool recovering() const override { return _rec != Rec::None; }
  uint32_t reinits() const override { return _reinits; }
#if defined(SDBLOCK_FAULT_INJECTION)
  void injectFault(Result r, uint32_t at_block, bool after_data,
                   bool reset_card = false) override;
#endif

private:
  // Recovery steps (see RECOVERY), one bounded action per step().
  enum class Rec : uint8_t {
    None, WaitReady, StopToken, StopGap, StopBusy, Reselect, Status, StatusByte,
    App, Count, Open, OpenGap,
    RiClock, RiClocks, RiCmd0, RiCmd8, RiR7, RiApp, RiAcmd41, RiCmd58, RiOcr,
    RiCmd6, RiToken, RiData, RiGap, RiDone
  };
  enum class State : uint8_t { Idle, Streaming, Closing };

  uint8_t xchg(uint8_t out);
  bool txOnly(const uint8_t *p, uint32_t n);
  void select();
  void deselect();
  void setClock(uint32_t hz);
  static uint32_t busClockHz(SPI_TypeDef *spi);
  uint8_t command(uint8_t idx, uint32_t arg);
  uint8_t appCommand(uint8_t idx, uint32_t arg);
  bool readyNow();
  bool waitReady(uint32_t timeout_us);
  Result readData(uint8_t *dst, uint32_t n);
  bool switchHighSpeed();
  Result checkUsable(bool allow_stream) const;
  Result setFault(Result r);
  Result pollBusy();
  Result streamFault(Result r);
  Result recoveryStep();
  void setRec(Rec next);
  void cmdStart(uint8_t idx, uint32_t arg, uint8_t crc = 0x01);
  Result reinitStep();
  void reselect();
  Result cmdStep();

  SPIClass _spi;
  SPI_TypeDef *_instance;
  Pin _cs;
  GPIO_TypeDef *_cs_port = nullptr;
  uint32_t _cs_mask = 0;

  bool _ready = false;
  bool _spi_fault = false;
  Result _fault = Result::Ok;
  uint32_t _blocks = 0;
  uint32_t _au_blocks = 0;
  uint32_t _clock_hz = 0;
  bool _high_speed = false;
  uint8_t _last_cmd = 0;
  uint8_t _last_r1 = 0xFF;
  uint8_t _begin_attempts = 0;

  State _state = State::Idle;
  bool _submitted = false;
  bool _card_busy = false;
  bool _in_stream = false;      // the card may be inside CMD25 (survives a fault)
  uint32_t _busy_t0 = 0;
  uint32_t _piece = PIECE_BYTES;
  uint32_t _off = 0;            // bytes of the submitted block sent
  uint32_t _blocks_written = 0;
  uint32_t _busy_max_us = 0;
  uint32_t _stream_lba = 0;     // the stream's first block and its count
  uint32_t _stream_count = 0;

  Rec _rec = Rec::None;
  bool _cmd25 = false;          // CMD25 open: a stop token is due before anything else
  uint32_t _rec_t0 = 0;         // start of the recovery step under way
  bool _xfer_faulted = false;   // a stream fault in this block's transfer
  bool _resend = false;         // the faulted block is still in _buf
  uint32_t _failures = 0;       // stream faults in a row
  uint32_t _recoveries = 0;
  uint32_t _reinits = 0;
  uint32_t _lost_blocks = 0;
  Result _last_stream_fault = Result::Ok;
  bool _reinit = false;         // the next recovery re-initialises the card
  bool _unconfirmed = false;    // the card took the last block, programming not confirmed
  uint32_t _bus_hz = 0;         // the clock begin() was asked for
  uint32_t _ri_t0 = 0;          // ACMD41 loop start (ms)
  uint8_t _ri_k = 0;            // bytes or attempts counted in a re-init step
  uint8_t _ri_cmd6 = 0;         // CMD6 round (check, then switch)
  uint8_t _ri_buf[4] = {};
  uint8_t _cmd_frame[7] = {};   // a command sent one byte per step
  uint8_t _cmd_pos = 0;
  uint8_t _cmd_polls = 0;
#if defined(SDBLOCK_FAULT_INJECTION)
  Result _inject = Result::Ok;
  uint32_t _inject_block = 0;
  bool _inject_after_data = false;
  bool _inject_reset = false;
#endif

  // Placed by the back end; any CPU-reachable RAM suits polled SPI.
  alignas(4) uint8_t _buf[BLOCK_SIZE];
};

#endif  // !SPI_SR_TXP
