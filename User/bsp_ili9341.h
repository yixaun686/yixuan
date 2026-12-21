#ifndef __BSP_ILI9341_H
#define __BSP_ILI9341_H

#include "stm32f10x.h"

/*
 * 野火指南者（STM32F103VET6）3.2 寸 TFT 液晶屏驱动
 * 液晶控制器：ILI9341，分辨率 240 x 320，16 位 FSMC 并口
 *
 * 原理图（野火_指南者原理图_2020-05-06.pdf）接线：
 *   FSMC_D0~D15 : PD14 PD15 PD0 PD1 PE7~PE15 PD8 PD9 PD10
 *   LCD_CS      : PD7  (FSMC_NE1)
 *   LCD_RS      : PD11 (FSMC_A16)
 *   LCD_WR      : PD5  (FSMC_NWE)
 *   LCD_RD      : PD4  (FSMC_NOE)
 *   LCD_RST     : PE1
 *   LCD_BL      : PD12 (背光，低电平点亮)
 */

#define LCD_WIDTH   240U
#define LCD_HEIGHT  320U

void ILI9341_Init(void);
void ILI9341_BackLight(uint8_t on);
void ILI9341_SetWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void ILI9341_WritePixel(uint16_t color);
void ILI9341_DrawPixel(uint16_t x, uint16_t y, uint16_t color);
void ILI9341_Clear(uint16_t color);

#endif /* __BSP_ILI9341_H */
