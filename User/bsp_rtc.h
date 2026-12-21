#ifndef __BSP_RTC_H
#define __BSP_RTC_H

#include "stm32f10x.h"

/*
 * 野火指南者（STM32F103VET6）片上 RTC 走时
 *   时钟源：HSE/128 = 8MHz/128 = 62500Hz（主晶振经 PLL 供 CPU 使用，必然起振，
 *           无需等待 LSE，精度由 8MHz 晶振保证），分频 62500 得到 1Hz。
 *   复位/不断电时：备份域保留，RTC 继续走时；
 *   断电后（未装 CR1220 电池）：每次上电用“固件编译时刻”重新初始化并走时。
 */
typedef struct
{
    uint16_t year;
    uint8_t  month;     /* 1 ~ 12 */
    uint8_t  day;       /* 1 ~ 31 */
    uint8_t  week;      /* 0=星期日, 1=星期一, ... 6=星期六 */
    uint8_t  hour;
    uint8_t  min;
    uint8_t  sec;
} RTC_DateTime_TypeDef;

void RTC_Init(void);
void RTC_GetDateTime(RTC_DateTime_TypeDef *dt);

#endif /* __BSP_RTC_H */
