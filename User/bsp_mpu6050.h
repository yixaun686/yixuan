#ifndef __BSP_MPU6050_H
#define __BSP_MPU6050_H

#include "stm32f10x.h"

/*
 * MPU6050 六轴姿态传感器（GY-521 模块）
 * 接线：SCL = PB6，SDA = PB7（软件模拟 I2C，开漏输出，模块自带 4.7k 上拉）
 *       地址 AD0=0 时为 0x68（7 位地址）
 * 需要先调用 Timebase_Init() 提供微秒延时。
 */
typedef struct
{
    int16_t ax;
    int16_t ay;
    int16_t az;
    int16_t temp_raw;
    int16_t gx;
    int16_t gy;
    int16_t gz;
} MPU6050_Data_TypeDef;

typedef struct
{
    float pitch;        /* 俯仰角，单位度（绕 Y 轴） */
    float roll;         /* 横滚角，单位度（绕 X 轴） */
    float temp_c;       /* 芯片温度 ℃ */
} MPU6050_Attitude_TypeDef;

/* 配置 PB6/PB7 并初始化 MPU6050，返回 1 成功（检测到 WHO_AM_I），0 失败 */
uint8_t MPU6050_Init(void);

/* 连续读 14 字节原始数据（加速度、温度、陀螺仪），返回 1 成功 */
uint8_t MPU6050_Read(MPU6050_Data_TypeDef *d);

/* 由加速度原始值计算俯仰角 / 横滚角，由温度原始值计算芯片温度 */
void MPU6050_CalcAttitude(const MPU6050_Data_TypeDef *d, MPU6050_Attitude_TypeDef *att);

#endif /* __BSP_MPU6050_H */
