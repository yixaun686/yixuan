/*
 * 野火指南者（STM32F103VET6）三色灯 + 蜂鸣器 按键控制
 * 全部按原理图接法：
 *   三色灯 D3 共阳极接 3V3，阴极经限流电阻接 MCU —— 低电平点亮
 *     R -> PB5（470R R26）
 *     G -> PB0（330R R24）
 *     B -> PB1（100R R14）
 *   蜂鸣器 BEEP1：PA8 经 R19 1K 驱动 Q4(S8050)，高电平响
 *   KEY1：PA0，R4 4.7K 下拉，按下接 3V3 —— 按下为高电平
 *   KEY2：PC13，R5 4.7K 下拉，按下接 3V3 —— 按下为高电平
 *
 * 功能：
 *   KEY1 按一下亮灯（红→绿→蓝 三色轮换，每 800ms 换色），再按一下灭灯
 *   KEY2 按一下响（短短长 循环），再按一下停止；停响后灯照常亮，互不影响
 *
 * 串口：USART1 115200 8N1，PA9(TX)/PA10(RX)，收到即回显，printf 可用
 */
#include "stm32f10x.h"
#include "bsp_beep.h"
#include "bsp_led.h"
#include "bsp_usart.h"

#define KEY1_DOWN()   ((GPIOA->IDR & GPIO_Pin_0)  != 0)   /* 按下为高 */
#define KEY2_DOWN()   ((GPIOC->IDR & GPIO_Pin_13) != 0)   /* 按下为高 */

static const uint8_t s_colors[3] = { LED_COLOR_RED, LED_COLOR_GREEN, LED_COLOR_BLUE };

static uint32_t s_ms;

static uint8_t  s_led_on;
static uint8_t  s_led_idx;
static uint32_t s_led_time;

static uint8_t  s_beep_on;
static uint8_t  s_beep_step;
static uint8_t  s_beep_phase;
static uint32_t s_beep_time;

static const uint16_t s_beep_on_ms[3]  = { 150, 150, 500 };
static const uint16_t s_beep_off_ms[3] = { 150, 150, 800 };

static void SysTick_Init(void)
{
    SysTick->LOAD = SystemCoreClock / 1000U - 1;
    SysTick->VAL  = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
}

static uint32_t Millis(void)
{
    while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) != 0)
    {
        s_ms++;
    }
    return s_ms;
}

static void Key_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOC, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_0;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IPD;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_13;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IPD;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOC, &GPIO_InitStructure);
}

static void Key_Scan(void)
{
    static uint8_t  k1_last, k2_last;
    static uint32_t k1_time, k2_time;
    uint8_t k1 = KEY1_DOWN() ? 1 : 0;
    uint8_t k2 = KEY2_DOWN() ? 1 : 0;

    if ((k1 != k1_last) && ((s_ms - k1_time) >= 100))
    {
        k1_time = s_ms;
        k1_last = k1;

        if (k1)
        {
            s_led_on = !s_led_on;
            if (s_led_on)
            {
                s_led_idx  = 0;
                s_led_time = s_ms;
                LED_SetColor(s_colors[s_led_idx]);
            }
            else
            {
                LED_SetColor(LED_COLOR_NONE);
            }
        }
    }

    if ((k2 != k2_last) && ((s_ms - k2_time) >= 100))
    {
        k2_time = s_ms;
        k2_last = k2;

        if (k2)
        {
            s_beep_on = !s_beep_on;
            if (s_beep_on)
            {
                s_beep_step  = 0;
                s_beep_phase = 0;
                s_beep_time  = s_ms;
                BEEP_ON();
            }
            else
            {
                BEEP_OFF();
            }
        }
    }
}

int main(void)
{
    uint8_t ch;

    SysTick_Init();
    LED_Init();
    BEEP_Init();
    Key_Init();
    USART_Config();
    USART_SendString("\r\nUSART1 ready: 115200 8N1\r\n");

    while (1)
    {
        Millis();
        Key_Scan();

        /* 串口收到什么就回什么 */
        if (USART_GetByte(&ch))
        {
            USART_SendByte(ch);
        }

        if (s_led_on && ((s_ms - s_led_time) >= 800))
        {
            s_led_time = s_ms;
            s_led_idx  = (s_led_idx + 1) % 3;
            LED_SetColor(s_colors[s_led_idx]);
        }

        if (s_beep_on)
        {
            if (s_beep_phase == 0)
            {
                if ((s_ms - s_beep_time) >= s_beep_on_ms[s_beep_step])
                {
                    BEEP_OFF();
                    s_beep_phase = 1;
                    s_beep_time  = s_ms;
                }
            }
            else
            {
                if ((s_ms - s_beep_time) >= s_beep_off_ms[s_beep_step])
                {
                    BEEP_ON();
                    s_beep_phase = 0;
                    s_beep_step  = (s_beep_step + 1) % 3;
                    s_beep_time  = s_ms;
                }
            }
        }
    }
}
