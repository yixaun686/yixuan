#ifndef __BSP_TIMEBASE_H
#define __BSP_TIMEBASE_H

#include "stm32f10x.h"

/*
 * 微秒级时间基准：把 SysTick 配置为 24 位自由运行的递减计数器（时钟 = HCLK 72MHz），
 * 供 DHT11 单总线时序测量和主循环延时使用。
 * 注意：24 位计数器约 0.233s 回绕一次，只适合测量不超过 200ms 的间隔。
 */
void Timebase_Init(void);

/* 返回自 Timebase_Init 之后单调递增的 tick 计数（0xFFFFFF 回绕） */
uint32_t Timebase_Ticks(void);

/* 返回 32 位无符号差值，自动处理 24 位回绕 */
uint32_t Timebase_Elapsed(uint32_t start_ticks);

void DelayUs(uint32_t us);
void DelayMs(uint32_t ms);

#endif /* __BSP_TIMEBASE_H */
