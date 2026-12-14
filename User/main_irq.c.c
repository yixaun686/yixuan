/*
 * 野火指南者（STM32F103VET6）三色灯 + 蜂鸣器 按键控制（中断版）
 * 全部按原理图接法：
 *   三色灯 D3 共阳极接 3V3，阴极经限流电阻接 MCU —— 低电平点亮
 *     R -> PB5（470R R26）
 *     G -> PB0（330R R24）
 *     B -> PB1（100R R14）
 *   蜂鸣器 BEEP1：PA8 经 R19 1K 驱动 Q4(S8050)，高电平响
 *   KEY1：PA0，R4 4.7K 下拉，按下接 3V3 —— 按下为高电平
 *   KEY2：PC13，R5 4.7K 下拉，按下接 3V3 —— 按下为高电平
 *
 * 本版用两个中断，主循环不再轮询按键、不再读 SysTick 的 COUNTFLAG：
 *   SysTick 中断：1ms 进一次 SysTick_Handler，里面只做 s_ms++
 *   EXTI0 中断：PA0（KEY1）上升沿 -> 翻转亮灯/灭灯
 *   EXTI15_10 中断：PC13（KEY2）上升沿 -> 翻转响/停响
 *   两个按键中断里都用 100ms 时间窗做软件消抖（抖动会在极短时间内反复触发上升沿）
 *
 * 功能：
 *   KEY1 按一下亮灯（红→绿→蓝 三色轮换，每 800ms 换色），再按一下灭灯
 *   KEY2 按一下响（短短长 循环），再按一下停止；停响后灯照常亮，互不影响
 *
 * 注意：本文件和 main.c 都有 main()，工程里同一时刻只能编译其中一个
 *
 * 串口：USART1 115200 8N1，PA9(TX)/PA10(RX)，收到即回显，printf 可用
 */
#include "stm32f10x.h"
#include "bsp_beep.h"
#include "bsp_led.h"
#include "bsp_usart.h"

#define KEY_DEBOUNCE_MS  100U   /* 按键消抖时间窗 */

static const uint8_t s_colors[3] = { LED_COLOR_RED, LED_COLOR_GREEN, LED_COLOR_BLUE };

static volatile uint32_t s_ms;      /* 毫秒计数：只在 SysTick 中断里累加 */

/* 下面这些既在中断里改、又在主循环里用，必须加 volatile，否则编译器可能优化成读缓存 */
static volatile uint8_t  s_led_on;
static volatile uint8_t  s_led_idx;
static volatile uint32_t s_led_time;

static volatile uint8_t  s_beep_on;
static volatile uint8_t  s_beep_step;
static volatile uint8_t  s_beep_phase;
static volatile uint32_t s_beep_time;

static uint32_t s_k1_time;          /* 按键消抖用，只在中断里访问 */
static uint32_t s_k2_time;

static const uint16_t s_beep_on_ms[3]  = { 150, 150, 500 };
static const uint16_t s_beep_off_ms[3] = { 150, 150, 800 };

/*
 * SysTick 初始化：内核时钟（HCLK = 72MHz）作时钟源，每 1ms 溢出一次并申请中断
 */
static void SysTick_Init(void)
{
    SysTick->LOAD = SystemCoreClock / 1000U - 1;
    SysTick->VAL  = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk |    /* HCLK 作为计数时钟 */
                    SysTick_CTRL_TICKINT_Msk   |    /* 计数到 0 时产生中断 */
                    SysTick_CTRL_ENABLE_Msk;
}

/*
 * SysTick 中断服务函数，1ms 进一次
 * 注意：本工程没有把 stm32f10x_it.c 加进编译，所以中断服务函数直接写在这里
 *       （如果以后把 stm32f10x_it.c 加进工程，要把它里面那个空的 SysTick_Handler 删掉）
 */
void SysTick_Handler(void)
{
    s_ms++;
}

/*
 * 按键外部中断初始化
 *   PA0  -> EXTI0，上升沿（按下瞬间）触发
 *   PC13 -> EXTI13，上升沿（按下瞬间）触发，共用 EXTI15_10 这一个中断向量
 * 说明：工程里没编译 stm32f10x_exti.c，所以 EXTI 用寄存器直配，NVIC 仍用库函数
 */
static void Key_EXTI_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    NVIC_InitTypeDef NVIC_InitStructure;

    /* AFIO 时钟必须开：EXTI 线要靠 AFIO 选到具体端口 */
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOC | RCC_APB2Periph_AFIO, ENABLE);

    /* 1. 引脚配成下拉输入（板上已有 4.7K 下拉，这里再开内部下拉做冗余） */
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_0;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IPD;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_13;
    GPIO_Init(GPIOC, &GPIO_InitStructure);

    /* 2. 端口映射（EXTICR1 的 bit3:0 选 line0，EXTICR4 的 bit7:4 选 line13） */
    AFIO->EXTICR[0] = (AFIO->EXTICR[0] & ~0x0000000FU) | 0x00000000U;   /* 0000 = 端口 A */
    AFIO->EXTICR[3] = (AFIO->EXTICR[3] & ~0x000000F0U) | 0x00000020U;   /* 0010 = 端口 C */

    /* 3. 只开上升沿触发：按下瞬间进一次中断，按住不放不会重复进 */
    EXTI->IMR  |= (1U << 0) | (1U << 13);                 /* 打开中断屏蔽 */
    EXTI->RTSR |= (1U << 0) | (1U << 13);                 /* 允许上升沿 */
    EXTI->FTSR &= ~((1U << 0) | (1U << 13));              /* 关闭下降沿 */
    EXTI->PR    = (1U << 0) | (1U << 13);                 /* 写 1 清零，先擦掉残留的挂起标志 */

    /* 4. NVIC：优先级分组 2，两个中断抢占优先级都是 1 */
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);

    NVIC_InitStructure.NVIC_IRQChannel                   = EXTI0_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        = 1;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

    NVIC_InitStructure.NVIC_IRQChannel                   = EXTI15_10_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        = 2;
    NVIC_Init(&NVIC_InitStructure);
}

/* KEY1 按下的动作：翻转亮灯/灭灯 */
static void Key1_OnPress(void)
{
    s_led_on = (uint8_t)!s_led_on;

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

/* KEY2 按下的动作：翻转响/停响 */
static void Key2_OnPress(void)
{
    s_beep_on = (uint8_t)!s_beep_on;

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

/*
 * KEY1（PA0）外部中断服务函数
 * 进中断后第一件事：清挂起标志，否则退出后会被同一个标志反复触发
 */
void EXTI0_IRQHandler(void)
{
    uint32_t pending = EXTI->PR & (1U << 0);      /* 先取出来，省得反复读 volatile 寄存器 */

    if (pending != 0U)
    {
        EXTI->PR = (1U << 0);                     /* 写 1 清除挂起位 */

        if ((s_ms - s_k1_time) >= KEY_DEBOUNCE_MS)
        {
            s_k1_time = s_ms;
            Key1_OnPress();
        }
    }
}

/*
 * KEY2（PC13）外部中断服务函数，和 EXTI10~15 共用一个向量
 */
void EXTI15_10_IRQHandler(void)
{
    uint32_t pending = EXTI->PR & (1U << 13);

    if (pending != 0U)
    {
        EXTI->PR = (1U << 13);

        if ((s_ms - s_k2_time) >= KEY_DEBOUNCE_MS)
        {
            s_k2_time = s_ms;
            Key2_OnPress();
        }
    }
}

int main(void)
{
    uint8_t ch;

    SysTick_Init();      /* 1ms 时基，s_ms 全部由 SysTick 中断累加 */
    LED_Init();
    BEEP_Init();
    Key_EXTI_Init();     /* 按键走外部中断，主循环不再扫描 */
    USART_Config();
    USART_SendString("\r\nUSART1 ready: 115200 8N1\r\n");

    while (1)
    {
        /* 串口收到什么就回什么 */
        if (USART_GetByte(&ch))
        {
            USART_SendByte(ch);
        }

        /* 亮灯状态下每 800ms 换一种颜色 */
        if (s_led_on && ((s_ms - s_led_time) >= 800U))
        {
            s_led_time = s_ms;
            s_led_idx  = (uint8_t)((s_led_idx + 1U) % 3U);
            LED_SetColor(s_colors[s_led_idx]);
        }

        /* 蜂鸣器按"短短长"的节奏响，全部靠 s_ms 计时，不占用中断 */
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
                    s_beep_step  = (uint8_t)((s_beep_step + 1U) % 3U);
                    s_beep_time  = s_ms;
                }
            }
        }
    }
}





