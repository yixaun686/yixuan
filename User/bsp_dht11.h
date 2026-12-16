#ifndef __BSP_DHT11_H
#define __BSP_DHT11_H

#include "stm32f10x.h"

/*
 * 野火指南者（STM32F103VET6）DHT11 温湿度传感器
 * DATA 接 PE6，VCC 接 3.3V/5V，GND 接 GND（DATA 需上拉，模块一般自带）
 */
#define DHT11_GPIO_CLK      RCC_APB2Periph_GPIOE
#define DHT11_GPIO_PORT     GPIOE
#define DHT11_GPIO_PIN      GPIO_Pin_6

#define DHT11_OK            0
#define DHT11_ERROR         1

typedef struct
{
    uint8_t humi_int;       /* 湿度整数部分 %RH */
    uint8_t humi_dec;       /* 湿度小数部分 */
    uint8_t temp_int;       /* 温度整数部分 ℃ */
    uint8_t temp_dec;       /* 温度小数部分 */
} DHT11_Data_TypeDef;

void DHT11_Init(void);
uint8_t DHT11_Read(DHT11_Data_TypeDef *data);

/* 分步读取接口（给 FreeRTOS 时间片任务用）：
 * DHT11_Start 拉低总线发开始信号，间隔 >=18ms 后再调用 DHT11_ReadAfterStart 完成读取 */
void DHT11_Start(void);
uint8_t DHT11_ReadAfterStart(DHT11_Data_TypeDef *data);

#endif /* __BSP_DHT11_H */
