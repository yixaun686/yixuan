#ifndef __BSP_BEEP_H
#define __BSP_BEEP_H

#include "stm32f10x.h"

/* 蜂鸣器接 PA8：高电平响，低电平停 */
#define BEEP_GPIO_PORT  GPIOA
#define BEEP_GPIO_PIN   GPIO_Pin_8

#define BEEP_ON()       (BEEP_GPIO_PORT->BSRR = BEEP_GPIO_PIN)   /* PA8=1，蜂鸣器响 */
#define BEEP_OFF()      (BEEP_GPIO_PORT->BRR  = BEEP_GPIO_PIN)   /* PA8=0，蜂鸣器停 */

void BEEP_Init(void);

#endif /* __BSP_BEEP_H */




