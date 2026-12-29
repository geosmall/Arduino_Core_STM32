/* LL raised several warnings, ignore them */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"

#ifdef STM32F1xx
  #include "stm32f1xx_ll_sdmmc.c"
#elif STM32F2xx
  #include "stm32f2xx_ll_sdmmc.c"
#elif STM32F4xx
  #include "stm32f4xx_ll_sdmmc.c"
#elif STM32F7xx
  #include "stm32f7xx_ll_sdmmc.c"
#elif STM32H5xx
  #include "stm32h5xx_ll_sdmmc.c"
#elif STM32H7xx
  /* The LL's software waits for a command's response flag, which back up the
     SDMMC's own 64-clock response timeout: 5 s a command, 1e8 ms (about 28 h) for
     CMD12, which HAL_SD_IRQHandler() sends from the interrupt. Bounded here so a
     wedged SDMMC cannot hold the CPU: 10 ms a command, 500 ms for CMD12. Nominal:
     the LL counts 8 CPU cycles a pass, a pass takes longer (H743 at 400 MHz:
     20 ms and 1.0 s).
     The LL takes whole milliseconds. Dividing SystemCoreClock by 1000 here makes them
     microseconds (its only use in the LL is these waits), so that a driver whose card is
     set up may shorten the commands' wait through sdmmc_cmd_timeout_us: a reply then
     takes microseconds, but about 0.6 ms at the 400 kHz of the card's set-up. */
  #include "stm32h7xx_hal.h"
  #ifdef SDMMC_CMDTIMEOUT
    uint32_t sdmmc_cmd_timeout_us = 10000U;
    #undef SDMMC_CMDTIMEOUT
    #define SDMMC_CMDTIMEOUT          (sdmmc_cmd_timeout_us)
    #undef SDMMC_STOPTRANSFERTIMEOUT
    #define SDMMC_STOPTRANSFERTIMEOUT ((uint32_t)500000U)
    #undef SDMMC_MAXERASETIMEOUT
    #define SDMMC_MAXERASETIMEOUT     ((uint32_t)63000000U)
    #define SystemCoreClock           (SystemCoreClock / 1000U)
  #endif
  #include "stm32h7xx_ll_sdmmc.c"
  #undef SystemCoreClock
#elif STM32L1xx
  #include "stm32l1xx_ll_sdmmc.c"
#elif STM32L4xx
  #include "stm32l4xx_ll_sdmmc.c"
#elif STM32L5xx
  #include "stm32l5xx_ll_sdmmc.c"
#elif STM32MP1xx
  #include "stm32mp1xx_ll_sdmmc.c"
#elif STM32U5xx
  #include "stm32u5xx_ll_sdmmc.c"
#endif
#pragma GCC diagnostic pop
