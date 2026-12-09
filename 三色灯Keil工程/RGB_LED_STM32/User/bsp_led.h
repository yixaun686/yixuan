#ifndef __BSP_LED_H
#define __BSP_LED_H

#include "stm32f10x.h"

/*
 * 野火指南者（STM32F103VET6）三色灯 RGBLED_5MM
 * 原理图：共阳极接 3V3，阴极经限流电阻接 MCU —— 低电平点亮
 *   红 R -> PB5（470R，TIM3_CH2）
 *   绿 G -> PB0（330R，TIM3_CH3）
 *   蓝 B -> PB1（100R，TIM3_CH4）
 */
#define LED_PORT        GPIOB
#define LED_R_PIN       GPIO_Pin_5
#define LED_G_PIN       GPIO_Pin_0
#define LED_B_PIN       GPIO_Pin_1
#define LED_ALL_PIN     (LED_R_PIN | LED_G_PIN | LED_B_PIN)

/* 颜色位掩码：单个用，也可以用 | 混色 */
#define LED_COLOR_NONE   0x00
#define LED_COLOR_RED    0x01
#define LED_COLOR_GREEN  0x02
#define LED_COLOR_BLUE   0x04
#define LED_COLOR_YELLOW (LED_COLOR_RED | LED_COLOR_GREEN)
#define LED_COLOR_PURPLE (LED_COLOR_RED | LED_COLOR_BLUE)
#define LED_COLOR_CYAN   (LED_COLOR_GREEN | LED_COLOR_BLUE)
#define LED_COLOR_WHITE  (LED_COLOR_RED | LED_COLOR_GREEN | LED_COLOR_BLUE)

void LED_Init(void);
void LED_SetColor(uint8_t color);

#endif /* __BSP_LED_H */
