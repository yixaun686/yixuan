#ifndef __BSP_KEY_H
#define __BSP_KEY_H

#include "stm32f10x.h"

/*
 * 野火指南者（STM32F103VET6）两个用户按键
 * KEY1 -> PA0，KEY2 -> PC13，4.7K 下拉，按下接 3V3（按下为高电平）
 */
#define KEY1_DOWN()   ((GPIOA->IDR & GPIO_Pin_0)  != 0)
#define KEY2_DOWN()   ((GPIOC->IDR & GPIO_Pin_13) != 0)

void Key_Init(void);

#endif /* __BSP_KEY_H */
