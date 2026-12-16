/*
 * 野火指南者（STM32F103VET6）DHT11 温湿度传感器 + 串口显示
 *
 * 硬件接法：
 *   DHT11  DATA -> PE6（VCC 接 3.3V/5V，GND 接 GND）
 *   USART1 PA9(TX) / PA10(RX)，115200 8N1（板载 CH340）
 *
 * 功能：上电初始化 DHT11，每 2 秒读一次温湿度并通过串口打印，
 *       读取失败时打印 DHT11 read error
 */
#include "stm32f10x.h"
#include "bsp_usart.h"
#include "bsp_dht11.h"

static void DelayMs(uint32_t ms)
{
    uint32_t reload = SystemCoreClock / 1000U;

    while (ms--)
    {
        SysTick->LOAD = reload - 1U;
        SysTick->VAL  = 0U;
        SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0U)
        {
        }
    }
    SysTick->CTRL = 0U;
}

int main(void)
{
    DHT11_Data_TypeDef dht;

    USART_Config();
    printf("\r\nDHT11 on Wildfire Guide (PE6) - USART1 115200 8N1\r\n");

    DHT11_Init();

    while (1)
    {
        if (DHT11_Read(&dht) == DHT11_OK)
        {
            printf("Temp: %u.%u C   Humi: %u.%u %%RH\r\n",
                   dht.temp_int, dht.temp_dec, dht.humi_int, dht.humi_dec);
        }
        else
        {
            printf("DHT11 read error\r\n");
        }

        DelayMs(2000);
    }
}
