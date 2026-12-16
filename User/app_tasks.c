/*
 * FreeRTOS 多任务演示：
 *   主任务 Master 负责时间分配，按固定顺序依次唤醒 5 个子任务，每个子任务工作 10ms 后挂起。
 *   一轮 5 个子任务共 50ms，循环往复。
 *
 * 子任务与原来的 5 个功能对应：
 *   DHT11   ：每 2s 读一次并通过串口打印
 *   Light   ：红绿灯，红灯 2s -> 绿灯亮 500ms / 灭 500ms 闪 3 次 -> 红灯，循环
 *   Beep    ：蜂鸣器，两长一短提示音（600ms / 600ms / 200ms），循环
 *   Key     ：KEY1 开关红绿灯，KEY2 开关蜂鸣器（100ms 消抖）
 *   Serial  ：串口命令 1 亮灯 2 灭灯 3 蜂鸣器响 4 蜂鸣器停
 *
 * 说明：单个子任务在自己 10ms 时间片里完成“一步”后主动 vTaskSuspend(NULL)；
 *       主任务到 10ms 会再次 vTaskSuspend 保证时间片边界，即便某步没做完也会被切换走。
 *       DHT11 例外：开始信号要求拉低 18~30ms（不能超过 30ms），10ms 时间片内做不完，
 *       所以 DHT11 读数据这一步临时把优先级提到主任务之上，一次连续读完（约 25ms）再挂起；
 *       读完后由主任务恢复它的优先级，其它时间片仍是 10ms。
 */
#include "FreeRTOS.h"
#include "task.h"

#include "app_tasks.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_dht11.h"
#include "bsp_usart.h"
#include "bsp_key.h"

#define SLICE_MS             10U      /* 主任务分配给每个子任务的时间片：10ms */
#define SUB_TASK_NUM         5U
#define MASTER_TASK_PRIO     2U
#define SUB_TASK_PRIO        1U
#define DHT11_BOOST_PRIO     3U       /* DHT11 读数据时临时高于主任务，保证 20ms 起始信号连续 */

#define RED_ON_MS            2000U
#define GREEN_TOGGLE_MS      500U
#define GREEN_BLINK_TIMES    3U

#define BEEP_REST_MS         1500U
#define KEY_DEBOUNCE_MS      100U
#define DHT11_PERIOD_MS      2000U

static TaskHandle_t s_sub_handles[SUB_TASK_NUM];

/* 子任务之间共享的控制标志（同一时刻只有一个子任务占用 CPU，不需要互斥） */
static volatile uint8_t s_led_on;       /* 1：红绿灯运行；0：灯全灭 */
static volatile uint8_t s_led_restart;  /* 1：从红灯重新开始 */
static volatile uint8_t s_beep_on;      /* 1：蜂鸣器响；0：停 */

static void vTaskDHT11(void *pvParameters);
static void vTaskLight(void *pvParameters);
static void vTaskBeep(void *pvParameters);
static void vTaskKey(void *pvParameters);
static void vTaskSerial(void *pvParameters);
static void vMasterTask(void *pvParameters);

/* 蜂鸣器“两长一短”节奏：响 600ms/停 200ms，响 600ms/停 200ms，响 200ms/停 200ms，再静音 1500ms */
static const uint16_t s_beep_on_ms[3]  = { 600U, 600U, 200U };
static const uint16_t s_beep_off_ms[3] = { 200U, 200U, 200U };

/* ------------------------------------------------------------------------- */
/* 子任务 1：DHT11 温湿度传感器                                              */
/* ------------------------------------------------------------------------- */
static void vTaskDHT11(void *pvParameters)
{
    DHT11_Data_TypeDef dht;
    TickType_t now;
    TickType_t t_print = 0U;
    uint8_t state = 1U;          /* 1 读数据；2 串口打印；0 等下一次 */
    uint8_t ok = DHT11_ERROR;

    (void)pvParameters;

    for (;;)
    {
        now = xTaskGetTickCount();

        if (state == 0U)
        {
            if ((now - t_print) >= DHT11_PERIOD_MS)
            {
                state = 1U;
            }
        }
        else if (state == 1U)
        {
            vTaskPrioritySet(NULL, DHT11_BOOST_PRIO);   /* 读数据期间不被 10ms 时间片切走 */
            ok = DHT11_Read(&dht);                      /* 开始信号 20ms + 读 40bit 约 4ms */
            state = 2U;
            /* 读完直接挂起；主任务唤醒后会把它恢复为 SUB_TASK_PRIO */
        }
        else
        {
            if (ok == DHT11_OK)
            {
                printf("Temp: %u.%u C   Humi: %u.%u %%RH\r\n",
                       dht.temp_int, dht.temp_dec, dht.humi_int, dht.humi_dec);
            }
            else
            {
                printf("DHT11 read error\r\n");
            }
            t_print = now;
            state = 0U;
        }

        vTaskSuspend(NULL);      /* 做完本时间片的一步，挂起等主任务下一轮唤醒 */
    }
}

/* ------------------------------------------------------------------------- */
/* 子任务 2：红绿灯                                                          */
/* ------------------------------------------------------------------------- */
static void vTaskLight(void *pvParameters)
{
    TickType_t now;
    TickType_t last_tick = 0U;
    uint8_t active = 0U;
    uint8_t stage = 0U;          /* 0 红灯亮；1 绿灯亮；2 绿灯灭 */
    uint8_t green_cnt = 0U;
    uint16_t duration;

    (void)pvParameters;

    for (;;)
    {
        now = xTaskGetTickCount();

        if (s_led_on == 0U)
        {
            if (active != 0U)
            {
                active = 0U;
                LED_SetColor(LED_COLOR_NONE);
            }
        }
        else if ((active == 0U) || (s_led_restart != 0U))
        {
            s_led_restart = 0U;
            active = 1U;
            stage = 0U;
            green_cnt = 0U;
            last_tick = now;
            LED_SetColor(LED_COLOR_RED);
        }
        else
        {
            duration = (stage == 0U) ? RED_ON_MS : GREEN_TOGGLE_MS;

            if ((now - last_tick) >= duration)
            {
                last_tick += duration;

                if (stage == 0U)
                {
                    stage = 1U;
                    green_cnt = 0U;
                    LED_SetColor(LED_COLOR_GREEN);
                }
                else if (stage == 1U)
                {
                    stage = 2U;
                    LED_SetColor(LED_COLOR_NONE);
                }
                else
                {
                    green_cnt++;
                    if (green_cnt >= GREEN_BLINK_TIMES)
                    {
                        stage = 0U;
                        LED_SetColor(LED_COLOR_RED);
                    }
                    else
                    {
                        stage = 1U;
                        LED_SetColor(LED_COLOR_GREEN);
                    }
                }
            }
        }

        vTaskSuspend(NULL);
    }
}

/* ------------------------------------------------------------------------- */
/* 子任务 3：蜂鸣器                                                          */
/* ------------------------------------------------------------------------- */
static void vTaskBeep(void *pvParameters)
{
    TickType_t now;
    TickType_t last_tick = 0U;
    uint8_t active = 0U;
    uint8_t step = 0U;
    uint8_t phase = 0U;          /* 0 正在响；1 正在停 */
    uint8_t rest = 0U;           /* 1 一轮“两长一短”结束后的 1.5s 静音 */
    uint16_t duration;

    (void)pvParameters;

    for (;;)
    {
        now = xTaskGetTickCount();

        if (s_beep_on == 0U)
        {
            if (active != 0U)
            {
                active = 0U;
                rest = 0U;
                BEEP_OFF();
            }
        }
        else if (active == 0U)
        {
            active = 1U;
            rest = 0U;
            step = 0U;
            phase = 0U;
            last_tick = now;
            BEEP_ON();
        }
        else if (rest != 0U)
        {
            if ((now - last_tick) >= BEEP_REST_MS)
            {
                last_tick += BEEP_REST_MS;
                rest = 0U;
                step = 0U;
                phase = 0U;
                BEEP_ON();
            }
        }
        else if (phase == 0U)
        {
            duration = s_beep_on_ms[step];
            if ((now - last_tick) >= duration)
            {
                last_tick += duration;
                BEEP_OFF();
                phase = 1U;
            }
        }
        else
        {
            duration = s_beep_off_ms[step];
            if ((now - last_tick) >= duration)
            {
                last_tick += duration;
                if (step >= 2U)
                {
                    rest = 1U;
                }
                else
                {
                    step++;
                    phase = 0U;
                    BEEP_ON();
                }
            }
        }

        vTaskSuspend(NULL);
    }
}

/* ------------------------------------------------------------------------- */
/* 子任务 4：按键                                                            */
/* ------------------------------------------------------------------------- */
static void vTaskKey(void *pvParameters)
{
    TickType_t now;
    TickType_t k1_change = 0U;
    TickType_t k2_change = 0U;
    uint8_t k1_raw = 0U;
    uint8_t k1_stable = 0U;
    uint8_t k2_raw = 0U;
    uint8_t k2_stable = 0U;
    uint8_t k1_now;
    uint8_t k2_now;

    (void)pvParameters;

    for (;;)
    {
        now = xTaskGetTickCount();

        /* KEY1(PA0)：按下为高，消抖 100ms 后翻转红绿灯开关 */
        k1_now = KEY1_DOWN() ? 1U : 0U;
        if (k1_now != k1_raw)
        {
            k1_raw = k1_now;
            k1_change = now;
        }
        else if ((k1_raw != k1_stable) && ((now - k1_change) >= KEY_DEBOUNCE_MS))
        {
            k1_stable = k1_raw;
            if (k1_stable != 0U)
            {
                s_led_on = (uint8_t)(!s_led_on);
                if (s_led_on != 0U)
                {
                    s_led_restart = 1U;
                }
            }
        }

        /* KEY2(PC13)：按下为高，消抖 100ms 后翻转蜂鸣器开关 */
        k2_now = KEY2_DOWN() ? 1U : 0U;
        if (k2_now != k2_raw)
        {
            k2_raw = k2_now;
            k2_change = now;
        }
        else if ((k2_raw != k2_stable) && ((now - k2_change) >= KEY_DEBOUNCE_MS))
        {
            k2_stable = k2_raw;
            if (k2_stable != 0U)
            {
                s_beep_on = (uint8_t)(!s_beep_on);
            }
        }

        vTaskSuspend(NULL);
    }
}

/* ------------------------------------------------------------------------- */
/* 子任务 5：串行（串口命令）                                                 */
/* ------------------------------------------------------------------------- */
static void vTaskSerial(void *pvParameters)
{
    uint8_t ch;

    (void)pvParameters;

    for (;;)
    {
        while (USART_GetByte(&ch) != 0U)
        {
            if (ch == '1')
            {
                s_led_on = 1U;
                s_led_restart = 1U;
                USART_SendString("CMD1: LED ON  (red 2s -> green blink x3)\r\n");
            }
            else if (ch == '2')
            {
                s_led_on = 0U;
                USART_SendString("CMD2: LED OFF\r\n");
            }
            else if (ch == '3')
            {
                s_beep_on = 1U;
                USART_SendString("CMD3: BEEP ON\r\n");
            }
            else if (ch == '4')
            {
                s_beep_on = 0U;
                USART_SendString("CMD4: BEEP OFF\r\n");
            }
        }

        vTaskSuspend(NULL);
    }
}

/* ------------------------------------------------------------------------- */
/* 主任务：时间分配，每个子任务 10ms                                         */
/* ------------------------------------------------------------------------- */
static void vMasterTask(void *pvParameters)
{
    uint8_t i;

    (void)pvParameters;

    for (;;)
    {
        for (i = 0U; i < SUB_TASK_NUM; i++)
        {
            vTaskResume(s_sub_handles[i]);                     /* 唤醒子任务 i */
            vTaskDelay(pdMS_TO_TICKS(SLICE_MS));               /* 给它 10ms 时间片 */

            if (i == 0U)
            {
                vTaskPrioritySet(s_sub_handles[0], SUB_TASK_PRIO); /* DHT11 读完恢复优先级 */
            }
            vTaskSuspend(s_sub_handles[i]);                    /* 到点收回 CPU */
        }
    }
}

/* ------------------------------------------------------------------------- */
/* 创建任务                                                                  */
/* ------------------------------------------------------------------------- */
static void prvCreateSubTask(TaskFunction_t fn, const char *name,
                             uint16_t stack_words, TaskHandle_t *handle)
{
    if (xTaskCreate(fn, name, stack_words, NULL, SUB_TASK_PRIO, handle) != pdPASS)
    {
        USART_SendString("\r\nSub task create failed\r\n");
        for (;;)
        {
        }
    }

    vTaskSuspend(*handle);      /* 先挂起，进入调度后由主任务按时间片唤醒 */
}

void AppTasks_Create(void)
{
    s_led_on = 1U;              /* 上电先跑红绿灯（原红绿灯程序上电默认亮灯） */
    s_led_restart = 1U;
    s_beep_on = 0U;             /* 蜂鸣器默认不响，按 KEY2 或发 3 打开 */

    prvCreateSubTask(vTaskDHT11,  "DHT11",  256U, &s_sub_handles[0]);
    prvCreateSubTask(vTaskLight,  "Light",  128U, &s_sub_handles[1]);
    prvCreateSubTask(vTaskBeep,   "Beep",   128U, &s_sub_handles[2]);
    prvCreateSubTask(vTaskKey,    "Key",    128U, &s_sub_handles[3]);
    prvCreateSubTask(vTaskSerial, "Serial", 256U, &s_sub_handles[4]);

    if (xTaskCreate(vMasterTask, "Master", 128U, NULL, MASTER_TASK_PRIO, NULL) != pdPASS)
    {
        USART_SendString("\r\nMaster task create failed\r\n");
        for (;;)
        {
        }
    }
}
