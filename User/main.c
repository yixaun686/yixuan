/*
 * 野火指南者（STM32F103VET6）三色灯（RGB LED）例程
 * 硬件：共阳极 RGBLED_5MM，3V3 供电；R->PB5  G->PB0  B->PB1，低电平点亮
 * 现象：红、绿、蓝、黄、紫、青、白 依次点亮，每种颜色 1 秒，循环
 */
#include "stm32f10x.h"
#include "bsp_led.h"

/* SysTick 轮询式毫秒延时（不占用中断） */
static void Delay_ms(uint32_t nms)
{
    uint32_t reload = SystemCoreClock / 1000U;   /* 1ms 计数值，72MHz 时为 72000 */

    while (nms--)
    {
        SysTick->LOAD = reload - 1;
        SysTick->VAL  = 0;
        SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk
                      | SysTick_CTRL_ENABLE_Msk;
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0)
        {
        }
    }
    SysTick->CTRL = 0;
}

/* 依次展示的颜色表 */
static const uint8_t s_colors[] =
{
    LED_COLOR_RED,
    LED_COLOR_GREEN,
    LED_COLOR_BLUE,
    LED_COLOR_YELLOW,
    LED_COLOR_PURPLE,
    LED_COLOR_CYAN,
    LED_COLOR_WHITE
};

int main(void)
{
    uint8_t i;

    LED_Init();

    while (1)
    {
        for (i = 0; i < sizeof(s_colors); i++)
        {
            LED_SetColor(s_colors[i]);
            Delay_ms(1000);
        }
        LED_SetColor(LED_COLOR_NONE);   /* 一轮结束，全部熄灭 */
        Delay_ms(1000);
    }
}
