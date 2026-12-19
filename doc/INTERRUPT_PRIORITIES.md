# Interrupt Priorities and the Polled Gyro

What priority each interrupt runs at in this core, how that compares with
Betaflight and INav, what is decided, and what has to be true before any of it
changes. Read this before changing an interrupt priority, attaching a gyro
data-ready interrupt in a flight sketch, or moving gyro reads to DMA.

References read: Betaflight `f97bdbcf5`, INav `940b9281b`, this core at
`288a940d3` (2026-12-14). Each claim below is marked **[code]** (read in the
source cited), **[derived]** (reasoned from the code, not observed) or
**[measured]**. Bench results are added as they exist.

## Summary

- **Gyro reads are polled in flight.** Betaflight's interrupt-driven modes are
  built in but no flight sketch uses them. Its interrupt-plus-DMA mode is safe
  only with Betaflight's scheduler lock, which this core's scheduler does not
  have. See "Why the gyro is polled".
- **SysTick stays at 0**, above everything, by design of `micros()`.
- **SPI DMA runs at 1**, the highest level the bus layer's critical sections
  can mask. Nothing that calls the bus from an interrupt may run at 0.
- **UART at 2 and USB at 3**, below SPI DMA, are the core's defaults
  (upstream: 1 and 1), checked at build time. Flown on the Air75 and the Pavo
  Pico II. See "Decisions and status".

## Priority schemes

Lower number wins in all three. The numbers are not comparable one for one:

| | Priority group | Preemption levels | Sub-priorities |
|---|---|---|---|
| Betaflight | 2 (`platform.h:857`) | 4 (0 to 3) | 4 |
| INav | 4 (`drivers/nvic.h:21`) | 16 | none |
| This core | 4 (`cores/arduino/main.cpp:37`) | 16 | none |

Interrupts at the same preemption level never preempt each other; one waits
for the other to finish.

## Comparison **[code]**

| Interrupt | Betaflight (level, sub) | INav | This core | Set in |
|---|---|---|---|---|
| SysTick | 3, lowest on F4, G4, H7; 0 on F7 (`TICK_INT_PRIORITY`, `startup/*_hal_conf.h`) | 0 on F7, H7; F4 uses CMSIS `SysTick_Config()`, which sets the lowest | 0 | `system/*/…_hal_conf_default.h` `TICK_INT_PRIORITY` |
| Gyro data-ready EXTI | 0, 0 | none: gyro is polled | 6; not attached by any flight sketch | `cores/arduino/stm32/interrupt.h:55` (`EXTI_IRQ_PRIO`), applied by `BF_Bus/src/arduino/bf_exti.cpp` |
| SPI DMA | 0, 0 | no entry | 1 | `BF_Bus/src/drivers/nvic.h` `NVIC_PRIO_SPI_DMA` |
| SDIO DMA | 0, 0 | 3 | 1 | `nvic.h` `NVIC_PRIO_SDIO_DMA` |
| I2C event, error | 0, 0 | 2 | 2 | `Wire/src/utility/twi.h:57` |
| UART | 1, 1 or 1, 2 | 5 | 2 (upstream: 1) | `cores/arduino/stm32/uart.h` `UART_IRQ_PRIO` |
| USB | 2, 0 | 5 (VCP 7) | 3 (upstream: 1) | `cores/arduino/stm32/usb/usbd_conf.h` `USBD_IRQ_PRIO` |
| Timers | 1, 1 | 3 | 14 | `cores/arduino/stm32/timer.h:32` |
| DShot DMA | 2, 1 | 3 (timer DMA) | no interrupt: completion is polled | `DShot/src/DShot_ll.cpp` |
| Other EXTI (receiver, baro, mag) | 3 | n/a | 6 | `interrupt.h:55` |
| Critical-section mask (`NVIC_PRIO_MAX`) | masks every level | masks 1 to 15 | masks 1 to 15 | `nvic.h` `NVIC_PRIO_MAX` |

What the references agree on, and this core follows: USB and UART sit
**below** the bus interrupts.

Which interrupts a flight image actually runs: a source search of one flight
sketch (2026-12-14) found SysTick, USB and UART only. The gyro is polled, the
sketch never starts SPI DMA or I2C, PWM output uses no timer interrupt and DShot
polls its DMA. This is from source, not from a linked image.

## Decisions and status

Each decision carries how far it has got. Update the row when it moves, with
the craft and date for a flight and the `tests/HW_TEST_STATUS.md` entry for a
bench result.

| Status | Meaning |
|---|---|
| Decided | Ruled on; code not changed |
| Implemented | In the core |
| Bench-checked | Measured on a rig; result in `tests/HW_TEST_STATUS.md` |
| Flown | Compared in flight against the craft's archived logs |

| Decision | Status (2026-12-19) | Next |
|---|---|---|
| SysTick at 0 | Flown: the core's default in every flight to date | none |
| Gyro read polled in flight | Flown on the previous IMU driver and on Betaflight's drivers: Air75 2026-12-16, Pavo Pico II 2026-12-19, each compared with the same sketch on the core before the change (`tests/HW_TEST_STATUS.md`, flight rows) | none |
| SPI DMA at 1, never 0 | Implemented, bench-checked. Not flown: no flight image runs SPI DMA | SD logging's acceptance runs |
| Gyro data-ready EXTI at 6, not attached in flight | Implemented | none: no supported chip needs data-ready reads |
| UART at 2, USB at 3 | Bench-checked: UART 2 and USB 3 read back from a running image on a G474 (HIL-007, 2026-12-15, `tests/IrqPriority_HW`); flight sketch builds for the G473 and F405 boards pass the build-time check. Flown: Air75 2026-12-16, Pavo Pico II 2026-12-19, no loss of control noticed by the pilot; the sketch counts no receiver dropouts | receiver check with SPI DMA running when SD logging flies |

## Reasons

### SysTick at 0

`micros()` is written around SysTick being above the critical-section mask:
inside a masked section it detects a pending tick and compensates
(`cores/arduino/stm32/clock.c:49-67`) **[code]**. The handler only counts a
tick, so its cost to everything else is short and bounded. Lowering it to match
Betaflight would put the scheduler's time base at risk for no gain
**[derived]**.

### SPI DMA at 1, never 0

`spiSequence()` and `spiAbortTransfer()` protect the bus queue with
`ATOMIC_BLOCK(NVIC_PRIO_MAX)` (`BF_Bus/src/drivers/bus_spi.c:462,516`)
**[code]**. Under priority group 4, BASEPRI cannot mask level 0. So any
interrupt that calls the bus layer (SPI DMA completion, a gyro data-ready
handler that starts a DMA read) must run at 1 or below, or it can enter the bus
queue while thread code is inside the critical section **[derived]**.
`NVIC_PRIO_MPU_INT_EXTI` in `nvic.h` still carries Betaflight's (0, 0); it is
not applied (`bf_exti.cpp` uses the core's 6). Do not start applying it without
changing its value.

### Why the gyro is polled

The flight sketches read the gyro with a blocking read from the flight task.
The `imu` library carries Betaflight's three read modes (`accgyro.h`
`gyroModeSPI_e`); on this core's scheduler they compare as follows.

| Mode | What it does | On this core's scheduler |
|---|---|---|
| Polled (`GYRO_EXTI_NO_INT`) | Blocking read in the task | What flies. INav, where the scheduler comes from, reads its gyro the same way: its gyro drivers attach no data-ready interrupt **[code]** |
| Interrupt (`GYRO_EXTI_INT`) | The same blocking read (`accgyro_mpu.c:316-317`); the interrupt only timestamps the sample | The timestamp exists so Betaflight's scheduler can lock the gyro task to the gyro (`scheduler/scheduler.c:641-700`). This core's scheduler has no such lock, so the mode adds 2,000 to 8,000 interrupts a second and changes nothing **[derived]** |
| Interrupt + DMA (`GYRO_EXTI_INT_DMA`) | The interrupt starts a DMA read into the driver's buffer; the task copies from the buffer without waiting | **Unsafe without the lock.** See below |

The hazard in interrupt + DMA mode **[derived]**: the read functions copy the
buffer with no check that a transfer is in progress; Betaflight's comment is
"the worst that could happen is that we pick up an old value"
(`accgyro_mpu.c:259,345`). That holds in Betaflight because its scheduler lock
places the gyro task just after the DMA completes
(`gyroSyncEXTI = gyroLastEXTI + gyroDmaMaxDuration`, `accgyro_mpu.c:157`;
consumed at `scheduler.c:663`). Without the lock the task runs at any phase, so
it can copy while the DMA is writing and get a sample built from two readings:
a gyro spike into the control loop. A second effect: once in this mode, if the
interrupts stop (a lost line, a stalled transfer) the buffer keeps its last
contents and the read function still returns success, so the gyro reads frozen
rather than failed.

Polled reads have one known weakness: they are not synchronised to the gyro's
clock, so sample age varies by up to one gyro period and a sample is
occasionally repeated or skipped **[derived]**. Running the gyro faster than the
loop shrinks this without any interrupt.

### UART at 2, USB at 3

The core's defaults (`UART_IRQ_PRIO`, `cores/arduino/stm32/uart.h`;
`USBD_IRQ_PRIO`, `cores/arduino/stm32/usb/usbd_conf.h`), changed from
upstream's 1 and 1. They are set in the core, not per sketch, so no sketch can
miss them: a per-sketch `build_opt.h` override is silently absent from a sketch
without the file and silently dropped by a stale build cache.
`BF_Bus/src/arduino/bf_spi.c` fails the build if either is at or above SPI
DMA's level, or if SPI DMA is at a level the critical sections cannot mask.
The USB wake-up interrupt, enabled only with USB low-power mode, is set to 0
by a literal (`usbd_conf.c:118`) and does not follow `USBD_IRQ_PRIO`.

- Both references put USB and UART below their bus interrupts.
- A blocking bus call made from the USB interrupt (USB mass storage) can never
  complete while USB and SPI DMA share a level.
- With no SPI DMA and no USB traffic in flight, the UART is alone at its level
  either way, so the flight is expected to be unchanged **[derived]**. It is
  still a flight change: each craft's flight is compared with its archived
  logs, and everyone flying the core agrees before adopting it.
- Its purpose is met only once SPI DMA runs in flight; the receiver check then
  (below) is the evidence that matters.

**I2C** keeps 2 until I2C sensors move to Betaflight's I2C driver; its priority
is decided then.

## The receiver's byte budget

The UART takes one interrupt per received byte
(`HAL_UART_Receive_IT(..., 1)`, `cores/arduino/stm32/uart.c:811`) **[code]**.
Betaflight and INav receive SBUS and CRSF the same way; neither uses receive
DMA for the receiver (Betaflight: every `UARTn_RX_DMA_OPT` defaults to
`DMA_OPT_UNUSED`, `target/common_defaults_post.h:279`, and no board config
overrides it; INav: `RXNE` interrupt and per-byte callback,
`drivers/serial_uart.c:152`) **[code]**.

At CRSF's 420,000 baud a byte arrives about every 24 µs. An interrupt at the
same or a higher level that runs longer than that can cost a byte, and with it
a whole CRSF frame **[derived]**. The SPI DMA completion handler runs driver
callbacks and starts the next queued transfer, including short polled segments,
inside the interrupt (`bus_spi.c:613,698`). Its worst-case length with an SD
stack running is not measured.

So any change that adds work at level 1 or 2, or adds a new interrupt there,
must be checked against this budget: record the longest handler, and count UART
overrun errors and failed receiver frames under load. If bytes are lost, the
first remedy is to shorten what runs inside the bus interrupt; receive DMA for
the receiver is in neither reference.

## Before you change a priority

1. Does the interrupt call `BF_Bus` (`spiSequence()`, a DMA completion, a
   driver callback)? Then it must be at 1 or below, never 0.
2. Does it sit at or above the UART's level? Then measure its longest run
   against the receiver's byte budget.
3. Is it on a shared vector (`EXTI9_5`, `EXTI15_10`)? The priority applies to
   every pin on that vector, and a later `attachInterrupt()` on a sibling pin
   sets it back to `EXTI_IRQ_PRIO`.
4. Does a flight image run it? Then it is a flight change: flown behaviour is
   compared before and after, and other users of the core agree first.
5. Update the comparison table above.

## If you want to move the gyro from polled to data-ready reads

Polled is a decision, not an omission. Moving off it means all of the
following; skipping the first two reproduces the hazard described above.

1. **State what the interrupt is for.** Lower sample-age jitter can be had
   polled, by running the gyro faster than the loop. An interrupt is only
   worth its cost if the scheduler is locked to it (step 2) or the read time
   in the task must go (step 3).
2. **Give the scheduler Betaflight's gyro lock.** Port the block at
   `scheduler/scheduler.c:641-700`: it measures the gyro's real period from
   interrupt counts, accumulates the skew between the task's start and
   `gyroSyncEXTI`, and shifts the task's target time to remove it. It assumes
   Betaflight's model of one real-time gyro task that the scheduler busy-waits
   for. This core's `Scheduler` (INav's, with Betaflight's fit check added) has
   neither the lock nor that model, so this is a rework of the flight-critical
   scheduler, with its own plan and flight evidence.
3. **Or, for DMA without the lock, add a safe hand-off.** The task must never
   copy a buffer the DMA is writing: a second buffer swapped in the completion
   callback, or a copy made under the critical-section mask. Neither is in
   Betaflight; it is custom code in the flight path and needs to justify
   itself against the polled read it replaces (about 17 µs for both reads on a
   168 MHz G4 **[measured, ICM-42688-P]**).
4. **Detect a dead interrupt.** Betaflight chooses the mode once, at the first
   read. Add a check that fresh data keeps arriving (the completion flag
   `gyro->dataReady`, or the interrupt count) and a defined response when it
   stops, so a lost line cannot leave the loop flying on a frozen sample.
5. **Set up what the glue does not.** As the `imu` glue stands
   (`imu/src/arduino/imu_dev.c`): no interrupt pin reaches the driver
   (`extiTag` is `IO_TAG_NONE`); the first read, which fixes the mode, happens
   inside `imuDevOpen()` before any interrupt can be counted (Betaflight needs
   more than 1000, `GYRO_EXTI_DETECT_THRESHOLD`); data ready is routed off the
   pin after set-up; DMA is off for the device; and `spiInitBusDMA()` is never
   called. `spiInitBusDMA()` must be called once by the sketch after every bus
   device is registered: a second call drops DMA from buses already set up
   (`platform/common/stm32/bus_spi_hw.c:380-384`).
6. **Set the priorities.** The gyro interrupt goes to SPI DMA's level (1), as
   in Betaflight where the two share a level, and never to 0. For it to
   outrank USB and UART as it does in Betaflight, UART at 2 and USB at 3 must
   be in effect.
7. **Check the board.** The data-ready pin must be wired and named in the
   target header (`IMUConfig`), on a vector whose other pins can live at the
   same priority. Check signal integrity with the line active: one bench rig
   corrupts about 1 read in 10⁴ at 24 MHz once INT1 is connected.
8. **Prove it, in this order.** Bench: data in the new mode agrees bit for bit
   with a polled read of the same sample, zero mid-write copies over a long
   run, interrupt rate and interrupt-to-read delay on a logic analyser.
   Receiver: the byte-budget check above with the interrupt running. Flight:
   one craft first, compared with its archived polled logs in a matched
   regime, with the agreement of everyone flying the core.

Related: `doc/EXTI.md` (the core's EXTI layer), `doc/DMA.md`, `doc/TIME.md`,
`libraries/BF_Bus/src/drivers/nvic.h`, `libraries/imu/README.md`.
