#include "bsp_touch.h"

#define TOUCH_PEN_DOWN()   (GPIO_ReadInputDataBit(GPIOE, GPIO_Pin_4) == Bit_RESET)

void Touch_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOE | RCC_APB2Periph_GPIOD, ENABLE);

    /* XPT2046 模拟 SPI 引脚：CLK(PE0)、MOSI(PE2) 推挽输出，MISO(PE3) 上拉输入 */
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_0 | GPIO_Pin_2;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOE, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin  = GPIO_Pin_3;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOE, &GPIO_InitStructure);

    /* PENIRQ(PE4)：上拉输入，触摸时被 XPT2046 拉低 */
    GPIO_InitStructure.GPIO_Pin  = GPIO_Pin_4;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IPU;
    GPIO_Init(GPIOE, &GPIO_InitStructure);

    /* 片选 PD13：空闲拉高（不选中） */
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_13;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOD, &GPIO_InitStructure);
    GPIO_SetBits(GPIOD, GPIO_Pin_13);

    GPIO_ResetBits(GPIOE, GPIO_Pin_0 | GPIO_Pin_2);
}

uint8_t Touch_Scan(void)
{
    static uint8_t s_low_cnt  = 0;
    static uint8_t s_high_cnt = 0;
    static uint8_t s_pressed  = 0;

    if (TOUCH_PEN_DOWN())
    {
        s_high_cnt = 0;
        if (s_low_cnt < 3U)
        {
            s_low_cnt++;
        }
        if ((s_low_cnt >= 2U) && (s_pressed == 0U))
        {
            s_pressed = 1U;
            return 1U;      /* 一次新的触摸按下事件 */
        }
    }
    else
    {
        s_low_cnt = 0;
        if (s_high_cnt < 3U)
        {
            s_high_cnt++;
        }
        if (s_high_cnt >= 2U)
        {
            s_pressed = 0U; /* 松手，允许下一次触发 */
        }
    }
    return 0U;
}
