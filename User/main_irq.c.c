/*
 * 野火指南者（STM32F103VET6）—— SysTick 精准计时 + 串口指令控制
 * ----------------------------------------------------------------------------
 * 硬件接法（按原理图）：
 *   三色灯 D3 共阳极接 3V3，阴极经限流电阻接 MCU —— 低电平点亮
 *     R -> PB5    G -> PB0    B -> PB1
 *   蜂鸣器 BEEP1：PA8 经 R19 1K 驱动 Q4(S8050)，高电平响
 *   串口 USART1：PA9(TX) / PA10(RX)，115200 8N1（板载 CH340）
 *
 * 功能一：SysTick 精准控制红绿灯
 *   SysTick 配成 1ms 中断（72MHz / 1000 - 1 = 71999），时基就是"硬"的：
 *   红灯亮 2000ms  ->  绿灯亮 500ms / 灭 500ms 闪 3 次  ->  回到红灯，循环
 *   注意：亮灭时刻由 SysTick 中断里的状态机直接翻转引脚，
 *         主循环里不管做什么（等串口、发字符串）都不会让闪灯变慢或抖动。
 *
 * 功能二：串口发字符控制（不带换行也能识别，回车换行自动忽略）
 *   '1'  亮灯：红绿灯循环开始（从红灯重新计）
 *   '2'  闭灯：灯全灭，循环停止
 *   '3'  蜂鸣器响
 *   '4'  蜂鸣器不响
 *
 * 想改节奏只改下面三个宏，单位都是 ms
 * ----------------------------------------------------------------------------
 */
#include "stm32f10x.h"
#include "bsp_beep.h"
#include "bsp_led.h"
#include "bsp_usart.h"

#define RED_ON_MS            2000U   /* 红灯常亮时间 */
#define GREEN_TOGGLE_MS       500U   /* 绿灯亮/灭各持续 500ms */
#define GREEN_BLINK_TIMES       3U   /* 绿灯闪几下 */

static volatile uint32_t s_ms;            /* 毫秒计数，只在 SysTick 中断里累加 */

static volatile uint8_t  s_led_run;       /* 1：红绿灯循环运行中；0：灭灯 */
static uint8_t           s_led_stage;     /* 0 红灯亮 / 1 绿灯亮 / 2 绿灯灭 */
static uint32_t          s_led_elapsed;   /* 当前阶段已经过了多少 ms */
static uint8_t           s_green_cnt;     /* 绿灯已经亮了几次 */

/*
 * SysTick 初始化：内核时钟 HCLK = 72MHz，每 1ms 中断一次
 */
static void SysTick_Init(void)
{
    SysTick->LOAD = SystemCoreClock / 1000U - 1U;   /* 72 000 000 / 1000 - 1 = 71999 */
    SysTick->VAL  = 0U;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk |    /* 时钟源 = HCLK，不 8 分频 */
                    SysTick_CTRL_TICKINT_Msk   |    /* 计到 0 产生中断 */
                    SysTick_CTRL_ENABLE_Msk;        /* 启动计数 */
}

/*
 * 红绿灯状态机：每 1ms 被 SysTick 中断调用一次
 * 全部用"已经过去多少 ms"做判断，所以周期严格等于宏定义的值
 */
static void Led_Tick_1ms(void)
{
    s_led_elapsed++;

    switch (s_led_stage)
    {
    case 0:                                  /* 阶段 0：红灯常亮 */
        if (s_led_elapsed >= RED_ON_MS)
        {
            s_led_elapsed = 0U;
            s_green_cnt   = 0U;
            s_led_stage   = 1U;
            LED_SetColor(LED_COLOR_GREEN);
        }
        break;

    case 1:                                  /* 阶段 1：绿灯亮着 */
        if (s_led_elapsed >= GREEN_TOGGLE_MS)
        {
            s_led_elapsed = 0U;
            s_led_stage   = 2U;
            LED_SetColor(LED_COLOR_NONE);
        }
        break;

    default:                                 /* 阶段 2：绿灯灭着 */
        if (s_led_elapsed >= GREEN_TOGGLE_MS)
        {
            s_led_elapsed = 0U;
            s_green_cnt++;

            if (s_green_cnt >= GREEN_BLINK_TIMES)   /* 闪够次数，回红灯 */
            {
                s_led_stage = 0U;
                LED_SetColor(LED_COLOR_RED);
            }
            else                                    /* 继续闪绿灯 */
            {
                s_led_stage = 1U;
                LED_SetColor(LED_COLOR_GREEN);
            }
        }
        break;
    }
}

/*
 * SysTick 中断服务函数，1ms 进一次
 * 本工程没有把 stm32f10x_it.c 加进编译，所以中断函数直接写在这里
 */
void SysTick_Handler(void)
{
    s_ms++;

    if (s_led_run)
    {
        Led_Tick_1ms();
    }
}

/* 串口收到 '1'：亮灯，从红灯开始重新计时 */
static void Cmd_LedOn(void)
{
    s_led_run = 0U;              /* 先关掉，改状态时不会被中断打断 */
    s_led_stage   = 0U;
    s_led_elapsed = 0U;
    s_green_cnt   = 0U;
    LED_SetColor(LED_COLOR_RED);
    s_led_run = 1U;
}

/* 串口收到 '2'：闭灯 */
static void Cmd_LedOff(void)
{
    s_led_run = 0U;
    LED_SetColor(LED_COLOR_NONE);
}

int main(void)
{
    uint8_t ch;

    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);
    NVIC_SetPriority(SysTick_IRQn, 3U);      /* 低于串口中断(1)，避免互相打断 */

    SysTick_Init();                          /* 1ms 时基，先起表 */
    LED_Init();
    BEEP_Init();
    USART_Config();

    USART_SendString("\r\nSTM32 ready. SysTick = 1ms\r\n");
    USART_SendString("1:LED ON   2:LED OFF   3:BEEP ON   4:BEEP OFF\r\n");

    Cmd_LedOn();                             /* 上电先跑起来，方便直接看效果 */

    while (1)
    {
        if (USART_GetByte(&ch))              /* 环形缓冲里有新字节 */
        {
            switch (ch)
            {
            case '1':
                Cmd_LedOn();
                USART_SendString("CMD1: LED ON  (red 2s -> green blink x3)\r\n");
                break;

            case '2':
                Cmd_LedOff();
                USART_SendString("CMD2: LED OFF\r\n");
                break;

            case '3':
                BEEP_ON();
                USART_SendString("CMD3: BEEP ON\r\n");
                break;

            case '4':
                BEEP_OFF();
                USART_SendString("CMD4: BEEP OFF\r\n");
                break;

            default:                         /* 回车、换行、空格等一律忽略 */
                break;
            }
        }
    }
}
