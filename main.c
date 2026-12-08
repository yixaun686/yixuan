/*
 * 野火指南者（STM32F103VET6）蜂鸣器例程
 * 功能：循环播放“两长一短”共三声提示音
 * 硬件：蜂鸣器接 PA8，高电平响（Q4 S8050 驱动）
 * 适配：标准库/寄存器工程均可（仅依赖 stm32f10x.h）
 */
#include "stm32f10x.h"
#include "bsp_beep.h"

/* SysTick 轮询式毫秒延时（不占用中断） */
static void Delay_ms(uint32_t nms)
{
    uint32_t reload = SystemCoreClock / 1000U;   /* 1ms 计数值，72MHz 时为 72000 */

    while (nms--)
    {
        SysTick->LOAD = reload - 1;
        SysTick->VAL  = 0;
        SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk   /* 时钟源：HCLK */
                      | SysTick_CTRL_ENABLE_Msk;
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0)
        {
        }
    }
    SysTick->CTRL = 0;
}

/* 长响一声：响 600ms，停 200ms */
static void BEEP_Long(void)
{
    BEEP_ON();
    Delay_ms(200);
    BEEP_OFF();
    Delay_ms(200);
}

/* 短响一声：响 200ms，停 200ms */
static void BEEP_Short(void)
{
    BEEP_ON();
    Delay_ms(600);
    BEEP_OFF();
    Delay_ms(200);
}

/* 两长一短，共三声 */
static void BEEP_Play(void)
{
    BEEP_Short();    /* 第 1 声：短 */
    BEEP_Short();    /* 第 2 声：短 */
    BEEP_Long();   /* 第 3 声：长 */
}

int main(void)
{
    BEEP_Init();

    while (1)
    {
        BEEP_Play();     /* 响一遍“两长一短” */
        Delay_ms(1500);  /* 每遍之间停 1.5s；只想响一遍就把上一行移出 while */
    }


    
}
