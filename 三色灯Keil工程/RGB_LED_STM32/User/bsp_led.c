#include "bsp_led.h"

/*
 * 三色灯初始化：PB0 / PB1 / PB5 推挽输出 50MHz
 * 共阳极，初始化后输出高电平（全灭）
 */
void LED_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = LED_ALL_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(LED_PORT, &GPIO_InitStructure);

    /* 先拉高，上电默认不亮，避免复位瞬间闪一下 */
    GPIO_SetBits(LED_PORT, LED_ALL_PIN);
}

/*
 * 设置颜色：color 为 LED_COLOR_xxx 的按位或
 * 共阳极 —— 引脚输出低电平点亮，高电平熄灭
 */
void LED_SetColor(uint8_t color)
{
    uint16_t on_bits  = 0;   /* 需要拉低的引脚（点亮） */
    uint16_t off_bits = 0;   /* 需要拉高的引脚（熄灭） */

    if (color & LED_COLOR_RED)   on_bits |= LED_R_PIN;   else off_bits |= LED_R_PIN;
    if (color & LED_COLOR_GREEN) on_bits |= LED_G_PIN;   else off_bits |= LED_G_PIN;
    if (color & LED_COLOR_BLUE)  on_bits |= LED_B_PIN;   else off_bits |= LED_B_PIN;

    LED_PORT->BSRR = (uint32_t)off_bits;   /* 置 1 -> 输出高 -> 灭 */
    LED_PORT->BRR  = on_bits;              /* 置 1 -> 输出低 -> 亮 */
}
