/*
 * 野火指南者（STM32F103VET6）3.2 寸 TFT 液晶屏驱动（ILI9341，240x320）
 *
 * 接线（见野火_指南者原理图_2020-05-06.pdf 的“液晶接口”页）：
 *   FSMC_D0~D15 : PD14 PD15 PD0 PD1 PE7~PE15 PD8 PD9 PD10
 *   LCD_CS      : PD7  (FSMC_NE1，Bank1 基地址 0x6000 0000)
 *   LCD_RS      : PD11 (FSMC_A16，16 位总线时对应 HADDR17，偏移 0x20000)
 *   LCD_WR      : PD5  (FSMC_NWE)
 *   LCD_RD      : PD4  (FSMC_NOE)
 *   LCD_RST     : PE1
 *   LCD_BL      : PD12 (背光，低电平点亮，高电平熄灭)
 */
#include "bsp_ili9341.h"

/* 命令口 / 数据口地址：NE1 = 0x60000000，RS(A16) = 0 为命令、= 1 为数据 */
#define LCD_REG  (*((volatile uint16_t *)0x60000000UL))
#define LCD_RAM  (*((volatile uint16_t *)0x60020000UL))

static void ILI9341_DelayMs(uint32_t ms)
{
    uint32_t reload = SystemCoreClock / 1000U;

    while (ms--)
    {
        SysTick->LOAD = reload - 1U;
        SysTick->VAL  = 0U;
        SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_ENABLE_Msk;
        while ((SysTick->CTRL & SysTick_CTRL_COUNTFLAG_Msk) == 0U)
        {
        }
    }
    SysTick->CTRL = 0U;
}

/* 写命令 / 写数据 */
static void ILI9341_WriteCmd(uint8_t cmd)
{
    LCD_REG = cmd;
}

static void ILI9341_WriteData(uint8_t dat)
{
    LCD_RAM = dat;
}

/* 配置 FSMC 引脚：PD 口 + PE 口 */
static void ILI9341_GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOD | RCC_APB2Periph_GPIOE, ENABLE);

    /* 背光 PD12：普通推挽输出。背光为低电平点亮，初始化期间先输出高电平保持熄灭，避免看到花屏 */
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_12;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_Out_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOD, &GPIO_InitStructure);
    GPIO_SetBits(GPIOD, GPIO_Pin_12);

    /* 复位 PE1：普通推挽输出 */
    GPIO_InitStructure.GPIO_Pin   = GPIO_Pin_1;
    GPIO_Init(GPIOE, &GPIO_InitStructure);

    /* FSMC 数据线、片选、读写控制线、地址线：复用推挽输出 */
    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_0 | GPIO_Pin_1 | GPIO_Pin_4 | GPIO_Pin_5 |
                                  GPIO_Pin_7 | GPIO_Pin_8 | GPIO_Pin_9 | GPIO_Pin_10 |
                                  GPIO_Pin_11 | GPIO_Pin_14 | GPIO_Pin_15;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(GPIOD, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin = GPIO_Pin_7 | GPIO_Pin_8 | GPIO_Pin_9 | GPIO_Pin_10 |
                                  GPIO_Pin_11 | GPIO_Pin_12 | GPIO_Pin_13 | GPIO_Pin_14 |
                                  GPIO_Pin_15;
    GPIO_Init(GPIOE, &GPIO_InitStructure);
}

/* 配置 FSMC：Bank1 NOR/PSRAM1，16 位异步 SRAM 模式，读写分开定时 */
static void ILI9341_FSMC_Config(void)
{
    FSMC_NORSRAMInitTypeDef FSMC_NORSRAMInitStructure;
    FSMC_NORSRAMTimingInitTypeDef readTiming;
    FSMC_NORSRAMTimingInitTypeDef writeTiming;

    RCC_AHBPeriphClockCmd(RCC_AHBPeriph_FSMC, ENABLE);

    /* 读时序（适当放宽，保证稳定） */
    readTiming.FSMC_AddressSetupTime      = 0x0F;
    readTiming.FSMC_AddressHoldTime       = 0x00;
    readTiming.FSMC_DataSetupTime         = 0x3F;
    readTiming.FSMC_BusTurnAroundDuration = 0x00;
    readTiming.FSMC_CLKDivision           = 0x00;
    readTiming.FSMC_DataLatency           = 0x00;
    readTiming.FSMC_AccessMode            = FSMC_AccessMode_A;

    /* 写时序 */
    writeTiming.FSMC_AddressSetupTime      = 0x09;
    writeTiming.FSMC_AddressHoldTime       = 0x00;
    writeTiming.FSMC_DataSetupTime         = 0x08;
    writeTiming.FSMC_BusTurnAroundDuration = 0x00;
    writeTiming.FSMC_CLKDivision           = 0x00;
    writeTiming.FSMC_DataLatency           = 0x00;
    writeTiming.FSMC_AccessMode            = FSMC_AccessMode_A;

    FSMC_NORSRAMInitStructure.FSMC_Bank                  = FSMC_Bank1_NORSRAM1;
    FSMC_NORSRAMInitStructure.FSMC_DataAddressMux        = FSMC_DataAddressMux_Disable;
    FSMC_NORSRAMInitStructure.FSMC_MemoryType            = FSMC_MemoryType_SRAM;
    FSMC_NORSRAMInitStructure.FSMC_MemoryDataWidth       = FSMC_MemoryDataWidth_16b;
    FSMC_NORSRAMInitStructure.FSMC_BurstAccessMode       = FSMC_BurstAccessMode_Disable;
    FSMC_NORSRAMInitStructure.FSMC_AsynchronousWait      = FSMC_AsynchronousWait_Disable;
    FSMC_NORSRAMInitStructure.FSMC_WaitSignalPolarity    = FSMC_WaitSignalPolarity_Low;
    FSMC_NORSRAMInitStructure.FSMC_WrapMode              = FSMC_WrapMode_Disable;
    FSMC_NORSRAMInitStructure.FSMC_WaitSignalActive      = FSMC_WaitSignalActive_BeforeWaitState;
    FSMC_NORSRAMInitStructure.FSMC_WriteOperation        = FSMC_WriteOperation_Enable;
    FSMC_NORSRAMInitStructure.FSMC_WaitSignal            = FSMC_WaitSignal_Disable;
    FSMC_NORSRAMInitStructure.FSMC_ExtendedMode          = FSMC_ExtendedMode_Enable;
    FSMC_NORSRAMInitStructure.FSMC_WriteBurst            = FSMC_WriteBurst_Disable;
    FSMC_NORSRAMInitStructure.FSMC_ReadWriteTimingStruct = &readTiming;
    FSMC_NORSRAMInitStructure.FSMC_WriteTimingStruct     = &writeTiming;

    FSMC_NORSRAMInit(&FSMC_NORSRAMInitStructure);
    FSMC_NORSRAMCmd(FSMC_Bank1_NORSRAM1, ENABLE);
}

/* 硬件复位：PE1 拉低 20ms，再拉高等待 120ms */
static void ILI9341_Reset(void)
{
    GPIO_ResetBits(GPIOE, GPIO_Pin_1);
    ILI9341_DelayMs(20);
    GPIO_SetBits(GPIOE, GPIO_Pin_1);
    ILI9341_DelayMs(120);
}

/* ILI9341 初始化序列（320x240 常见通用初始化，竖向 240x320、RGB565） */
static void ILI9341_REG_Config(void)
{
    /* 电源控制 B */
    ILI9341_WriteCmd(0xCF);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0xC1);
    ILI9341_WriteData(0x30);

    /* 上电时序控制 */
    ILI9341_WriteCmd(0xED);
    ILI9341_WriteData(0x64);
    ILI9341_WriteData(0x03);
    ILI9341_WriteData(0x12);
    ILI9341_WriteData(0x81);

    /* 驱动时序控制 A */
    ILI9341_WriteCmd(0xE8);
    ILI9341_WriteData(0x85);
    ILI9341_WriteData(0x10);
    ILI9341_WriteData(0x7A);

    /* 电源控制 A */
    ILI9341_WriteCmd(0xCB);
    ILI9341_WriteData(0x39);
    ILI9341_WriteData(0x2C);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x34);
    ILI9341_WriteData(0x02);

    /* 泵压比控制 */
    ILI9341_WriteCmd(0xF7);
    ILI9341_WriteData(0x20);

    /* 驱动时序控制 B */
    ILI9341_WriteCmd(0xEA);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x00);

    /* 电源控制 1 */
    ILI9341_WriteCmd(0xC0);
    ILI9341_WriteData(0x23);

    /* 电源控制 2 */
    ILI9341_WriteCmd(0xC1);
    ILI9341_WriteData(0x10);

    /* VCOM 控制 1 */
    ILI9341_WriteCmd(0xC5);
    ILI9341_WriteData(0x3E);
    ILI9341_WriteData(0x28);

    /* VCOM 控制 2 */
    ILI9341_WriteCmd(0xC7);
    ILI9341_WriteData(0x86);

    /* 存储访问控制：320x240 横屏（MV=0/MX 路径实测为 320 宽 x 240 高），RGB 顺序 */
    ILI9341_WriteCmd(0x36);
    ILI9341_WriteData(0x40);

    /* 垂直滚动起始地址 */
    ILI9341_WriteCmd(0x37);
    ILI9341_WriteData(0x00);

    /* 像素格式：16 位 RGB565 */
    ILI9341_WriteCmd(0x3A);
    ILI9341_WriteData(0x55);

    /* 帧率控制 */
    ILI9341_WriteCmd(0xB1);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x18);

    /* 显示功能控制 */
    ILI9341_WriteCmd(0xB6);
    ILI9341_WriteData(0x08);
    ILI9341_WriteData(0x82);
    ILI9341_WriteData(0x27);

    /* 关闭 3G Gamma */
    ILI9341_WriteCmd(0xF2);
    ILI9341_WriteData(0x00);

    /* Gamma 曲线选择 */
    ILI9341_WriteCmd(0x26);
    ILI9341_WriteData(0x01);

    /* 正向 Gamma 校正 */
    ILI9341_WriteCmd(0xE0);
    ILI9341_WriteData(0x0F);
    ILI9341_WriteData(0x31);
    ILI9341_WriteData(0x2B);
    ILI9341_WriteData(0x0C);
    ILI9341_WriteData(0x0E);
    ILI9341_WriteData(0x08);
    ILI9341_WriteData(0x4E);
    ILI9341_WriteData(0xF1);
    ILI9341_WriteData(0x37);
    ILI9341_WriteData(0x07);
    ILI9341_WriteData(0x10);
    ILI9341_WriteData(0x03);
    ILI9341_WriteData(0x0E);
    ILI9341_WriteData(0x09);
    ILI9341_WriteData(0x00);

    /* 反向 Gamma 校正 */
    ILI9341_WriteCmd(0xE1);
    ILI9341_WriteData(0x00);
    ILI9341_WriteData(0x0E);
    ILI9341_WriteData(0x14);
    ILI9341_WriteData(0x03);
    ILI9341_WriteData(0x11);
    ILI9341_WriteData(0x07);
    ILI9341_WriteData(0x31);
    ILI9341_WriteData(0xC1);
    ILI9341_WriteData(0x48);
    ILI9341_WriteData(0x08);
    ILI9341_WriteData(0x0F);
    ILI9341_WriteData(0x0C);
    ILI9341_WriteData(0x31);
    ILI9341_WriteData(0x36);
    ILI9341_WriteData(0x0F);

    /* 退出睡眠 */
    ILI9341_WriteCmd(0x11);
    ILI9341_DelayMs(120);

    /* 开启显示 */
    ILI9341_WriteCmd(0x29);
    ILI9341_DelayMs(20);
}

void ILI9341_Init(void)
{
    ILI9341_GPIO_Config();
    ILI9341_FSMC_Config();
    ILI9341_Reset();
    ILI9341_REG_Config();

    /* 设置全屏显示区域并准备写显存 */
    ILI9341_SetWindow(0, 0, LCD_WIDTH - 1U, LCD_HEIGHT - 1U);
}

/* 背光开关：PD12 低电平点亮背光，高电平熄灭（野火 3.2 寸屏 LCD_BK 为低电平有效） */
void ILI9341_BackLight(uint8_t on)
{
    if (on)
    {
        GPIO_ResetBits(GPIOD, GPIO_Pin_12);
    }
    else
    {
        GPIO_SetBits(GPIOD, GPIO_Pin_12);
    }
}

/* 设置矩形显示区域（x0,y0 为左上角，x1,y1 为右下角），随后自动进入写显存状态 */
void ILI9341_SetWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    ILI9341_WriteCmd(0x2A);
    ILI9341_WriteData((uint8_t)(x0 >> 8));
    ILI9341_WriteData((uint8_t)(x0 & 0xFF));
    ILI9341_WriteData((uint8_t)(x1 >> 8));
    ILI9341_WriteData((uint8_t)(x1 & 0xFF));

    ILI9341_WriteCmd(0x2B);
    ILI9341_WriteData((uint8_t)(y0 >> 8));
    ILI9341_WriteData((uint8_t)(y0 & 0xFF));
    ILI9341_WriteData((uint8_t)(y1 >> 8));
    ILI9341_WriteData((uint8_t)(y1 & 0xFF));

    ILI9341_WriteCmd(0x2C);
}

/* 向当前窗口连续写一个 RGB565 像素（调用前需已 SetWindow） */
void ILI9341_WritePixel(uint16_t color)
{
    LCD_RAM = color;
}

/* 画单个像素 */
void ILI9341_DrawPixel(uint16_t x, uint16_t y, uint16_t color)
{
    if ((x >= LCD_WIDTH) || (y >= LCD_HEIGHT))
    {
        return;
    }
    ILI9341_SetWindow(x, y, x, y);
    ILI9341_WritePixel(color);
}

/* 全屏填充一种颜色 */
void ILI9341_Clear(uint16_t color)
{
    uint32_t total = (uint32_t)LCD_WIDTH * LCD_HEIGHT;

    ILI9341_SetWindow(0, 0, LCD_WIDTH - 1U, LCD_HEIGHT - 1U);
    while (total--)
    {
        ILI9341_WritePixel(color);
    }
}
