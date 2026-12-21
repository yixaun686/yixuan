#ifndef __FONT_UI_H
#define __FONT_UI_H

#include <stdint.h>

/* 1bpp 点阵字形：宽 w 像素、高 UI_BIG_H / UI_CN_H，逐行存储，每行 rb 字节，高位在左 */
typedef struct
{
    uint8_t w;
    uint8_t rb;
    const uint8_t *bits;
} UI_Glyph;

#define FONT_BIG_H          48U
#define FONT_MID_H          22U
#define FONT_CN_H           25U

/* 大号字形索引：0~9 数字，随后 : . - ° C % */
#define BIG_0       0U
#define BIG_1       1U
#define BIG_2       2U
#define BIG_3       3U
#define BIG_4       4U
#define BIG_5       5U
#define BIG_6       6U
#define BIG_7       7U
#define BIG_8       8U
#define BIG_9       9U
#define BIG_COLON   10U
#define BIG_DOT     11U
#define BIG_MINUS   12U
#define BIG_DEG     13U
#define BIG_C       14U
#define BIG_PERCENT 15U
#define FONT_BIG_COUNT 16U

/* 数字等宽字格（秒数跳动时不左右抖动）以及冒号/小数点/度号的前进宽度 */
#define FONT_BIG_DIGIT_CELL 33U
#define FONT_BIG_COLON_ADV  15U
#define FONT_BIG_DOT_ADV    13U
#define FONT_BIG_DEG_ADV    21U

/* 中号字形索引（用于姿态界面里的 6050 芯片温度行） */
#define MID_0       0U
#define MID_1       1U
#define MID_2       2U
#define MID_3       3U
#define MID_4       4U
#define MID_5       5U
#define MID_6       6U
#define MID_7       7U
#define MID_8       8U
#define MID_9       9U
#define MID_DOT     10U
#define MID_MINUS   11U
#define MID_DEG     12U
#define MID_C       13U
#define FONT_MID_COUNT 14U
#define FONT_MID_DIGIT_CELL 16U
#define FONT_MID_DOT_ADV    6U
#define FONT_MID_MINUS_ADV  10U
#define FONT_MID_DEG_ADV    10U

/* 中文字形索引 */
#define CN_SHI      0U   /* 时 */
#define CN_JIAN     1U   /* 间 */
#define CN_XING     2U   /* 星 */
#define CN_QI       3U   /* 期 */
#define CN_YI       4U   /* 一 */
#define CN_ER       5U   /* 二 */
#define CN_SAN      6U   /* 三 */
#define CN_SI       7U   /* 四 */
#define CN_WU       8U   /* 五 */
#define CN_LIU      9U   /* 六 */
#define CN_RI       10U  /* 日 */
#define CN_WEN      11U  /* 温 */
#define CN_SHI2     12U  /* 湿 */
#define CN_DU       13U  /* 度 */
#define CN_QING     14U  /* 轻 */
#define CN_CHU      15U  /* 触 */
#define CN_QIE      16U  /* 切 */
#define CN_HUAN     17U  /* 换 */
#define CN_PING     18U  /* 屏 */
#define CN_MU       19U  /* 幕 */
#define CN_ZHUANG   20U  /* 状 */
#define CN_TAI      21U  /* 态 */
#define CN_ZHENG    22U  /* 正 */
#define CN_CHANG    23U  /* 常 */
#define CN_JIAN2    24U  /* 检 */
#define CN_CE       25U  /* 测 */
#define CN_ZHONG    26U  /* 中 */
#define CN_WEI      27U  /* 未 */
#define CN_JIE      28U  /* 接 */
#define CN_CHUAN    29U  /* 传 */
#define CN_GAN      30U  /* 感 */
#define CN_QI2      31U  /* 器 */
#define CN_ZI       32U  /* 姿 */
#define CN_YANG     33U  /* 仰 */
#define CN_HENG     34U  /* 横 */
#define CN_GUN      35U  /* 滚 */
#define CN_XIN      36U  /* 芯 */
#define CN_PIAN     37U  /* 片 */
#define CN_FU       38U  /* 俯 */
#define CN_BU       39U  /* 步 */
#define CN_SHU      40U  /* 数 */
#define CN_PIN      41U  /* 频 */
#define CN_FEN      42U  /* 分 */
#define CN_JING     43U  /* 静 */
#define CN_ZHI      44U  /* 止 */
#define CN_XING2    45U  /* 行 */
#define CN_ZOU      46U  /* 走 */
#define CN_PAO      47U  /* 跑 */
#define FONT_CN_COUNT 48U
#define FONT_CN_GAP 2U

extern const UI_Glyph Font_Big[FONT_BIG_COUNT];
extern const UI_Glyph Font_Mid[FONT_MID_COUNT];
extern const UI_Glyph Font_Cn[FONT_CN_COUNT];

#endif /* __FONT_UI_H */
