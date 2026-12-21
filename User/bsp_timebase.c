#include "bsp_timebase.h"

#define TIMEBASE_MASK   0x00FFFFFFUL

void Timebase_Init(void)
{
    SysTick->CTRL = 0U;
    SysTick->LOAD = TIMEBASE_MASK;
    SysTick->VAL  = 0U;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
}

uint32_t Timebase_Ticks(void)
{
    return (TIMEBASE_MASK - (SysTick->VAL & TIMEBASE_MASK)) & TIMEBASE_MASK;
}

uint32_t Timebase_Elapsed(uint32_t start_ticks)
{
    return (Timebase_Ticks() - start_ticks) & TIMEBASE_MASK;
}

void DelayUs(uint32_t us)
{
    uint32_t cycles = us * (SystemCoreClock / 1000000U);
    uint32_t start  = Timebase_Ticks();

    while (Timebase_Elapsed(start) < cycles)
    {
    }
}

void DelayMs(uint32_t ms)
{
    while (ms--)
    {
        DelayUs(1000U);
    }
}
