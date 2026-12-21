#ifndef __BSP_DHT11_H
#define __BSP_DHT11_H

#include "stm32f10x.h"

/*
 * DHT11 温湿度传感器（单总线）
 * 野火指南者板载“DHT11/DS18B20”接口：DATA 接 PE6（模块自带 4.7k 上拉）
 * 若把模块用杜邦线插到了别排针上，可用 DHT11_SetPin() 切换数据引脚（PB6 / PC4 / PC13 等）。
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

/* 初始化默认引脚 PE6（延时基准需先调用 Timebase_Init） */
void DHT11_Init(void);

/* 运行时切换数据引脚（自动开对应 GPIO 时钟并置空闲高电平） */
void DHT11_SetPin(GPIO_TypeDef *port, uint16_t pin);

/* 读一次温湿度：阻塞约 25ms，两次读取间隔建议不小于 1s */
uint8_t DHT11_Read(DHT11_Data_TypeDef *data);

/* 分步读取接口：DHT11_Start 拉低总线，>=18ms 后调用 DHT11_ReadAfterStart */
void DHT11_Start(void);
uint8_t DHT11_ReadAfterStart(DHT11_Data_TypeDef *data);

#endif /* __BSP_DHT11_H */
