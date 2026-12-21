#ifndef __BSP_TOUCH_H
#define __BSP_TOUCH_H

#include "stm32f10x.h"

/*
 * 野火 3.2 寸电阻触摸屏（XPT2046）引脚定义（据野火官方指南者例程 bsp_xpt2046_lcd.c）：
 *   PENIRQ 笔中断 : PE4  低电平表示正在触摸
 *   SPI_CS        : PD13（低电平有效，本程序不用坐标，仅保持空闲高电平）
 *   SPI_CLK       : PE0
 *   SPI_MOSI      : PE2
 *   SPI_MISO      : PE3
 * 界面切换只需要“是否被触摸”，直接轮询 PENIRQ 即可。
 */
void Touch_Init(void);

/*
 * 在主循环里每 10ms 左右调用一次。
 * 检测到一次完整的“按下”事件返回 1（按住不放不会重复返回），否则返回 0。
 */
uint8_t Touch_Scan(void);

#endif /* __BSP_TOUCH_H */
