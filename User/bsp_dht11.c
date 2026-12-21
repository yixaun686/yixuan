#include "bsp_dht11.h"
#include "bsp_timebase.h"

/*
 * DHT11 时序全部以 SysTick 24 位自由计数器（bsp_timebase）为基准，
 * 不依赖 DWT，脱离调试器也能稳定测量脉宽。
 */

static GPIO_TypeDef *s_port = DHT11_GPIO_PORT;
static uint16_t      s_pin  = DHT11_GPIO_PIN;

#define DHT11_OUT_LOW()     (s_port->BRR  = s_pin)
#define DHT11_OUT_HIGH()    (s_port->BSRR = s_pin)
#define DHT11_IN()          (GPIO_ReadInputDataBit(s_port, s_pin))

#define US_TO_TICKS(us)     ((us) * (SystemCoreClock / 1000000U))

static void DHT11_ModeOut(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.GPIO_Pin   = s_pin;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(s_port, &GPIO_InitStructure);
}

static void DHT11_ModeIn(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.GPIO_Pin   = s_pin;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IPU;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(s_port, &GPIO_InitStructure);
}

/* 等待总线变为指定电平，超时返回 DHT11_ERROR */
static uint8_t DHT11_WaitLevel(uint8_t level, uint32_t timeout_us)
{
    uint32_t start = Timebase_Ticks();
    uint32_t max   = US_TO_TICKS(timeout_us);

    while (DHT11_IN() != level)
    {
        if (Timebase_Elapsed(start) > max)
        {
            return DHT11_ERROR;
        }
    }
    return DHT11_OK;
}

/* 读一个字节：每位以 50us 低电平开始，高电平 26~28us 为 0、70us 为 1 */
static uint8_t DHT11_ReadByte(uint8_t *byte)
{
    uint8_t  i;
    uint8_t  value = 0U;
    uint32_t t0;
    uint32_t high_ticks;

    for (i = 0U; i < 8U; i++)
    {
        if (DHT11_WaitLevel(1U, 100U) != DHT11_OK)      /* 等 50us 低电平结束 */
        {
            return DHT11_ERROR;
        }

        t0 = Timebase_Ticks();

        if (DHT11_WaitLevel(0U, 100U) != DHT11_OK)      /* 等当前位高电平结束 */
        {
            return DHT11_ERROR;
        }

        high_ticks = Timebase_Elapsed(t0);

        value <<= 1;
        if (high_ticks > US_TO_TICKS(45U))              /* 大于 45us 判为 1 */
        {
            value |= 0x01U;
        }
    }

    *byte = value;
    return DHT11_OK;
}

static void DHT11_EnablePortClock(GPIO_TypeDef *port)
{
    if (port == GPIOA)
    {
        RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA, ENABLE);
    }
    else if (port == GPIOB)
    {
        RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);
    }
    else if (port == GPIOC)
    {
        RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOC, ENABLE);
    }
    else if (port == GPIOD)
    {
        RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOD, ENABLE);
    }
    else if (port == GPIOE)
    {
        RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOE, ENABLE);
    }
    else
    {
        /* 其它端口未使用 */
    }
}

void DHT11_SetPin(GPIO_TypeDef *port, uint16_t pin)
{
    s_port = port;
    s_pin  = pin;

    DHT11_EnablePortClock(port);
    DHT11_ModeOut();
    DHT11_OUT_HIGH();               /* 空闲状态总线拉高 */
}

void DHT11_Init(void)
{
    DHT11_SetPin(DHT11_GPIO_PORT, DHT11_GPIO_PIN);
}

/*
 * 主机发送起始信号：拉低总线，由调用者在 >=18ms 后再调用 DHT11_ReadAfterStart
 */
void DHT11_Start(void)
{
    DHT11_ModeOut();
    DHT11_OUT_LOW();
}

/*
 * 在 DHT11_Start 之后调用：释放总线并读完一帧
 * 返回 DHT11_OK 成功，DHT11_ERROR 无响应 / 时序错误 / 校验失败
 */
uint8_t DHT11_ReadAfterStart(DHT11_Data_TypeDef *data)
{
    uint8_t buf[5];
    uint8_t i;

    /* 直接切为带上拉的输入释放总线，避免驱动高电平与从机拉低“打架” */
    DHT11_ModeIn();

    /* 从机响应：80us 低电平 + 80us 高电平 */
    if (DHT11_WaitLevel(0U, 100U) != DHT11_OK)      /* 等从机拉低 */
    {
        goto fail;
    }
    if (DHT11_WaitLevel(1U, 150U) != DHT11_OK)      /* 等 80us 低电平结束 */
    {
        goto fail;
    }
    if (DHT11_WaitLevel(0U, 150U) != DHT11_OK)      /* 等 80us 高电平结束 */
    {
        goto fail;
    }

    for (i = 0U; i < 5U; i++)
    {
        if (DHT11_ReadByte(&buf[i]) != DHT11_OK)
        {
            goto fail;
        }
    }

    /* 等从机释放总线后恢复空闲高电平 */
    DHT11_WaitLevel(1U, 100U);
    DHT11_ModeOut();
    DHT11_OUT_HIGH();

    /* 校验和：湿度整数 + 湿度小数 + 温度整数 + 温度小数 */
    if ((uint8_t)(buf[0] + buf[1] + buf[2] + buf[3]) != buf[4])
    {
        return DHT11_ERROR;
    }

    data->humi_int = buf[0];
    data->humi_dec = buf[1];
    data->temp_int = buf[2];
    data->temp_dec = buf[3];

    return DHT11_OK;

fail:
    DHT11_ModeOut();
    DHT11_OUT_HIGH();
    return DHT11_ERROR;
}

/*
 * 读一次温湿度（阻塞版，开始信号低电平保持 20ms）
 * 两次读取间隔建议不小于 1s，由调用者控制
 */
uint8_t DHT11_Read(DHT11_Data_TypeDef *data)
{
    DHT11_Start();
    DelayMs(20U);
    return DHT11_ReadAfterStart(data);
}
