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
     20 ms and 1.0 s). */
  #include "stm32h7xx_hal.h"
  #ifdef SDMMC_CMDTIMEOUT
    #undef SDMMC_CMDTIMEOUT
    #define SDMMC_CMDTIMEOUT          ((uint32_t)10U)
    #undef SDMMC_STOPTRANSFERTIMEOUT
    #define SDMMC_STOPTRANSFERTIMEOUT ((uint32_t)500U)
  #endif
  #include "stm32h7xx_ll_sdmmc.c"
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
