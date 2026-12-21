#ifndef __FONT_ZHANGYANG_H
#define __FONT_ZHANGYANG_H

#include <stdint.h>

/* “张”“洋”两个字的 1bpp 点阵：104x104，逐行存储，每行 13 字节（高位在左） */
#define FONT_ZHANGYANG_W       104U
#define FONT_ZHANGYANG_H       104U
#define FONT_ZHANGYANG_BYTES   (104U * 13U)

/* 数字字形：16x32，逐行存储，每行 2 字节（高位在左），绘制时居中放在 18x34 字格中 */
#define FONT_DIGIT_W           16U
#define FONT_DIGIT_H           32U
#define FONT_DIGIT_ROW_BYTES   2U
#define FONT_DIGIT_BYTES       (FONT_DIGIT_H * FONT_DIGIT_ROW_BYTES)
#define FONT_DIGIT_CELL_W      18U
#define FONT_DIGIT_CELL_H      34U

extern const uint8_t Font_Zhang[FONT_ZHANGYANG_BYTES];
extern const uint8_t Font_Yang[FONT_ZHANGYANG_BYTES];
extern const uint8_t Font_Digit[10][FONT_DIGIT_BYTES];

#endif /* __FONT_ZHANGYANG_H */
