/*
 * MPU6050 六轴姿态传感器驱动（软件模拟 I2C）
 * 引脚：SCL = PB6，SDA = PB7（开漏输出，高电平由模块上拉电阻拉高）
 * 需要 Timebase_Init() 提供的 DelayUs() / DelayMs()（先初始化时间基准再调用本驱动）
 */
#include "bsp_mpu6050.h"
#include "bsp_timebase.h"
#include <math.h>

#define MPU_SCL_PIN     GPIO_Pin_6
#define MPU_SDA_PIN     GPIO_Pin_7
#define MPU_PORT        GPIOB
#define MPU_ADDR        0xD0U           /* 0x68 << 1（写地址） */

static void I2c_Delay(void)
{
    DelayUs(3U);
}

static void I2c_Scl(uint8_t level)
{
    if (level != 0U)
    {
        GPIO_SetBits(MPU_PORT, MPU_SCL_PIN);
    }
    else
    {
        GPIO_ResetBits(MPU_PORT, MPU_SCL_PIN);
    }
}

static void I2c_Sda(uint8_t level)
{
    if (level != 0U)
    {
        GPIO_SetBits(MPU_PORT, MPU_SDA_PIN);
    }
    else
    {
        GPIO_ResetBits(MPU_PORT, MPU_SDA_PIN);
    }
}

static uint8_t I2c_SdaRead(void)
{
    return (GPIO_ReadInputDataBit(MPU_PORT, MPU_SDA_PIN) != Bit_RESET) ? 1U : 0U;
}

static void I2c_Start(void)
{
    I2c_Sda(1U);
    I2c_Scl(1U);
    I2c_Delay();
    I2c_Sda(0U);
    I2c_Delay();
    I2c_Scl(0U);
    I2c_Delay();
}

static void I2c_Stop(void)
{
    I2c_Scl(0U);
    I2c_Delay();
    I2c_Sda(0U);
    I2c_Delay();
    I2c_Scl(1U);
    I2c_Delay();
    I2c_Sda(1U);
    I2c_Delay();
}

/* 返回 0 表示收到 ACK，1 表示 NACK */
static uint8_t I2c_WriteByte(uint8_t byte)
{
    uint8_t i;
    uint8_t nack;

    for (i = 0U; i < 8U; i++)
    {
        I2c_Sda(((byte & 0x80U) != 0U) ? 1U : 0U);
        byte = (uint8_t)(byte << 1);
        I2c_Delay();
        I2c_Scl(1U);
        I2c_Delay();
        I2c_Scl(0U);
    }

    I2c_Sda(1U);                        /* 释放 SDA 读从机 ACK */
    I2c_Delay();
    I2c_Scl(1U);
    I2c_Delay();
    nack = (I2c_SdaRead() == 0U) ? 0U : 1U;
    I2c_Scl(0U);
    I2c_Delay();
    return nack;
}

static uint8_t I2c_ReadByte(uint8_t send_ack)
{
    uint8_t i;
    uint8_t val = 0U;

    I2c_Sda(1U);                        /* 释放 SDA 由从机驱动 */
    for (i = 0U; i < 8U; i++)
    {
        I2c_Delay();
        I2c_Scl(1U);
        I2c_Delay();
        val = (uint8_t)(val << 1);
        if (I2c_SdaRead() != 0U)
        {
            val |= 0x01U;
        }
        I2c_Scl(0U);
    }

    I2c_Sda((send_ack != 0U) ? 0U : 1U);
    I2c_Delay();
    I2c_Scl(1U);
    I2c_Delay();
    I2c_Scl(0U);
    I2c_Sda(1U);
    I2c_Delay();
    return val;
}

static uint8_t Mpu_WriteReg(uint8_t reg, uint8_t val)
{
    I2c_Start();
    if (I2c_WriteByte(MPU_ADDR) != 0U)
    {
        I2c_Stop();
        return 0U;
    }
    if (I2c_WriteByte(reg) != 0U)
    {
        I2c_Stop();
        return 0U;
    }
    if (I2c_WriteByte(val) != 0U)
    {
        I2c_Stop();
        return 0U;
    }
    I2c_Stop();
    return 1U;
}

static uint8_t Mpu_ReadRegs(uint8_t reg, uint8_t *buf, uint8_t len)
{
    uint8_t i;

    I2c_Start();
    if (I2c_WriteByte(MPU_ADDR) != 0U)
    {
        I2c_Stop();
        return 0U;
    }
    if (I2c_WriteByte(reg) != 0U)
    {
        I2c_Stop();
        return 0U;
    }

    I2c_Start();                        /* 重复起始，切换为读 */
    if (I2c_WriteByte((uint8_t)(MPU_ADDR | 0x01U)) != 0U)
    {
        I2c_Stop();
        return 0U;
    }
    for (i = 0U; i < len; i++)
    {
        buf[i] = I2c_ReadByte((i == (uint8_t)(len - 1U)) ? 0U : 1U);
    }
    I2c_Stop();
    return 1U;
}

static void Mpu_GpioInit(void)
{
    GPIO_InitTypeDef gpio;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOB, ENABLE);

    gpio.GPIO_Pin   = MPU_SCL_PIN | MPU_SDA_PIN;
    gpio.GPIO_Mode  = GPIO_Mode_Out_OD;
    gpio.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(MPU_PORT, &gpio);

    GPIO_SetBits(MPU_PORT, MPU_SCL_PIN | MPU_SDA_PIN);
}

uint8_t MPU6050_Init(void)
{
    uint8_t id = 0U;

    Mpu_GpioInit();
    DelayMs(20U);

    /* 复位并唤醒，时钟选 X 轴陀螺 PLL */
    if (Mpu_WriteReg(0x6B, 0x80U) == 0U)
    {
        return 0U;
    }
    DelayMs(100U);
    if (Mpu_WriteReg(0x6B, 0x01U) == 0U)
    {
        return 0U;
    }

    /* 采样率 100Hz、DLPF、±2g、±250°/s */
    (void)Mpu_WriteReg(0x19U, 0x09U);
    (void)Mpu_WriteReg(0x1AU, 0x03U);
    (void)Mpu_WriteReg(0x1BU, 0x00U);
    (void)Mpu_WriteReg(0x1CU, 0x00U);

    if (Mpu_ReadRegs(0x75U, &id, 1U) == 0U)
    {
        return 0U;
    }
    if ((id == 0x00U) || (id == 0xFFU))
    {
        return 0U;
    }
    return 1U;
}

uint8_t MPU6050_Read(MPU6050_Data_TypeDef *d)
{
    uint8_t buf[14];

    if (Mpu_ReadRegs(0x3BU, buf, 14U) == 0U)
    {
        return 0U;
    }
    d->ax       = (int16_t)(((uint16_t)buf[0]  << 8) | buf[1]);
    d->ay       = (int16_t)(((uint16_t)buf[2]  << 8) | buf[3]);
    d->az       = (int16_t)(((uint16_t)buf[4]  << 8) | buf[5]);
    d->temp_raw = (int16_t)(((uint16_t)buf[6]  << 8) | buf[7]);
    d->gx       = (int16_t)(((uint16_t)buf[8]  << 8) | buf[9]);
    d->gy       = (int16_t)(((uint16_t)buf[10] << 8) | buf[11]);
    d->gz       = (int16_t)(((uint16_t)buf[12] << 8) | buf[13]);
    return 1U;
}

void MPU6050_CalcAttitude(const MPU6050_Data_TypeDef *d, MPU6050_Attitude_TypeDef *att)
{
    double ax = (double)d->ax / 16384.0;
    double ay = (double)d->ay / 16384.0;
    double az = (double)d->az / 16384.0;
    double horiz = sqrt(ay * ay + az * az);

    att->pitch = (float)(atan2(-ax, horiz) * 57.29577951);
    att->roll  = (float)(atan2(ay, az) * 57.29577951);
    att->temp_c = (float)((double)d->temp_raw / 340.0 + 36.53);
}
