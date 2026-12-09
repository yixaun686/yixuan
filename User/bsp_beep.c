#include "bsp_beep.h"

/* 初始化 PA8 为推挽输出，默认输出低电平（不响） */
void BEEP_Init(void)
{
    /* 1. 打开 GPIOA 时钟（APB2 总线） */
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN;

    /* 2. 配置 PA8：通用推挽输出，最大 50MHz */
    GPIOA->CRH &= ~(uint32_t)(0xF << 0);   /* PA8 对应 CRH 低 4 位：CNF8=00 */
    GPIOA->CRH |=  (uint32_t)(0x3 << 0);   /* MODE8=11 -> 50MHz 输出 */

    /* 3. 默认关断，蜂鸣器不响 */
    BEEP_OFF();



    
}
