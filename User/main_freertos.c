/*
 * 野火指南者（STM32F103VET6）FreeRTOS 多任务控制
 *
 * 硬件接法：
 *   三色灯：R->PB5  G->PB0  B->PB1（共阳，低电平点亮）
 *   蜂鸣器：PA8（高电平响）
 *   按键  ：KEY1->PA0  KEY2->PC13（按下为高）
 *   DHT11 ：DATA->PE6
 *   串口  ：USART1 PA9(TX) / PA10(RX)，115200 8N1
 *
 * 任务结构：
 *   Master 主任务按 10ms 时间片依次控制 DHT11、红绿灯、蜂鸣器、按键、串行 5 个子任务
 */
#include "stm32f10x.h"
#include "misc.h"
#include "FreeRTOS.h"
#include "task.h"

#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_usart.h"
#include "bsp_dht11.h"
#include "bsp_key.h"
#include "app_tasks.h"

int main(void)
{
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);

    USART_Config();

    USART_SendString("\r\nFreeRTOS multi-task demo start\r\n");
    USART_SendString("Master task: 5 subtasks, 10ms per task per round\r\n");
    USART_SendString("CMD: 1 LED ON  2 LED OFF  3 BEEP ON  4 BEEP OFF\r\n");
    USART_SendString("KEY1: LED ON/OFF  KEY2: BEEP ON/OFF\r\n");

    LED_Init();
    BEEP_Init();
    Key_Init();
    DHT11_Init();               /* 上电稳定 1s，此时调度器还未启动，可以直接阻塞 */

    AppTasks_Create();
    vTaskStartScheduler();

    USART_SendString("Scheduler start failed\r\n");
    while (1)
    {
    }
}
