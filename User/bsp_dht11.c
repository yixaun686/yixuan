#include "bsp_dht11.h"

/* DWT 周期计数器，用于精确的微秒级延时与脉宽测量 */
#define DWT_CTRL_REG        (*(volatile uint32_t *)0xE0001000UL)
#define DWT_CYCCNT_REG      (*(volatile uint32_t *)0xE0001004UL)
#define DEMCR_REG           (*(volatile uint32_t *)0xE000EDFCUL)

#define DHT11_OUT_LOW()     (DHT11_GPIO_PORT->BRR  = DHT11_GPIO_PIN)
#define DHT11_OUT_HIGH()    (DHT11_GPIO_PORT->BSRR = DHT11_GPIO_PIN)
#define DHT11_IN()          (GPIO_ReadInputDataBit(DHT11_GPIO_PORT, DHT11_GPIO_PIN))

static uint32_t s_cycles_per_us;

static void DHT11_DWT_Init(void)
{
    DEMCR_REG       |= (1UL << 24);         /* TRCENA：使能 DWT */
    DWT_CYCCNT_REG   = 0U;
    DWT_CTRL_REG    |= 1UL;                 /* CYCCNTENA：启动周期计数 */
    s_cycles_per_us  = SystemCoreClock / 1000000U;
}

static void DHT11_DelayUs(uint32_t us)
{
    uint32_t start = DWT_CYCCNT_REG;
    uint32_t ticks = us * s_cycles_per_us;

    while ((DWT_CYCCNT_REG - start) < ticks)
    {
    }
}

static void DHT11_DelayMs(uint32_t ms)
{
    DHT11_DelayUs(ms * 1000U);
}

static void DHT11_ModeOut(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.GPIO_Pin   = DHT11_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(DHT11_GPIO_PORT, &GPIO_InitStructure);
}

static void DHT11_ModeIn(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.GPIO_Pin   = DHT11_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_IPU;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(DHT11_GPIO_PORT, &GPIO_InitStructure);
}

/* 等待总线变为指定电平，超时返回 DHT11_ERROR */
static uint8_t DHT11_WaitLevel(uint8_t level, uint32_t timeout_us)
{
    uint32_t start = DWT_CYCCNT_REG;
    uint32_t max   = timeout_us * s_cycles_per_us;

    while (DHT11_IN() != level)
    {
        if ((DWT_CYCCNT_REG - start) > max)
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
    uint8_t  value = 0;
    uint32_t t0;
    uint32_t high_cycles;

    for (i = 0; i < 8; i++)
    {
        if (DHT11_WaitLevel(1, 100) != DHT11_OK)     /* 等 50us 低电平结束 */
        {
            return DHT11_ERROR;
        }

        t0 = DWT_CYCCNT_REG;

        if (DHT11_WaitLevel(0, 100) != DHT11_OK)     /* 等当前位高电平结束 */
        {
            return DHT11_ERROR;
        }

        high_cycles = DWT_CYCCNT_REG - t0;

        value <<= 1;
        if (high_cycles > 45U * s_cycles_per_us)     /* 大于 45us 判为 1 */
        {
            value |= 0x01;
        }
    }

    *byte = value;
    return DHT11_OK;
}

void DHT11_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(DHT11_GPIO_CLK, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = DHT11_GPIO_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(DHT11_GPIO_PORT, &GPIO_InitStructure);

    DHT11_OUT_HIGH();               /* 空闲状态总线拉高 */

    DHT11_DWT_Init();
    DHT11_DelayMs(1000);            /* 上电后传感器需约 1s 稳定 */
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

    DHT11_OUT_HIGH();
    DHT11_DelayUs(30);
    DHT11_ModeIn();

    /* 从机响应：80us 低电平 + 80us 高电平 */
    if (DHT11_WaitLevel(0, 100) != DHT11_OK)     /* 等从机拉低 */
    {
        goto fail;
    }
    if (DHT11_WaitLevel(1, 150) != DHT11_OK)     /* 等 80us 低电平结束 */
    {
        goto fail;
    }
    if (DHT11_WaitLevel(0, 150) != DHT11_OK)     /* 等 80us 高电平结束 */
    {
        goto fail;
    }

    for (i = 0; i < 5; i++)
    {
        if (DHT11_ReadByte(&buf[i]) != DHT11_OK)
        {
            goto fail;
        }
    }

    /* 等从机释放总线后恢复空闲高电平 */
    DHT11_WaitLevel(1, 100);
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
 * 两次读取间隔建议不小于 1s，这里由调用者控制
 */
uint8_t DHT11_Read(DHT11_Data_TypeDef *data)
{
    DHT11_Start();
    DHT11_DelayMs(20);
    return DHT11_ReadAfterStart(data);
}
