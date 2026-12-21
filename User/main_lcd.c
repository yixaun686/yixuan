/*
 * 野火指南者（STM32F103VET6）+ 3.2 寸 ILI9341 触摸屏
 *
 * 功能：四个界面，触摸屏幕任意位置循环切换
 *   界面 1（时间）  ：年-月-日、星期、实时时钟 HH:MM:SS（片上 RTC，HSE/128 走时）
 *   界面 2（温湿度）：DHT11 温度（℃）与湿度（%RH），每 2 秒刷新一次
 *   界面 3（姿态）  ：MPU6050 俯仰角、横滚角（°) 与 6050 芯片温度（℃），每 0.2 秒刷新
 *   界面 4（步态）  ：MPU6050 计步（步数）、步频（步/分）、步态状态（静止/行走/跑步）
 *                     加速度 50Hz 采样，峰值检测算法计步
 *   每个界面底部都有“状态”栏（设备自检状态，随当前界面显示对应传感器）：
 *     绿点 + 状态 正常      —— 当前界面所用传感器通信正常
 *     黄点 + 状态 检测中    —— 上电后尚未首次读到传感器
 *     橙点 + 状态 未接传感器 —— 未检测到 DHT11 / MPU6050 或读取失败
 *
 * 硬件资源（见 野火_指南者原理图_2020-05-06.pdf）：
 *   LCD    : FSMC 并口 320x240，背光 PD12 低电平点亮
 *   触摸   : XPT2046 电阻屏，PENIRQ = PE4（低电平表示触摸）
 *   DHT11  : 板载 DHT11/DS18B20 接口 DATA = PE6（另自动尝试 PC4 / PC13 / PB6 排针）
 *   MPU6050: 软件 I2C，SCL = PB6，SDA = PB7（GY-521 模块）
 *   RTC    : HSE/128 = 62500Hz 分频得到 1Hz；上电后从固件编译时刻走时
 */
#include "stm32f10x.h"
#include "bsp_ili9341.h"
#include "bsp_timebase.h"
#include "bsp_touch.h"
#include "bsp_rtc.h"
#include "bsp_dht11.h"
#include "bsp_mpu6050.h"
#include "font_ui.h"
#include "font_zhangyang.h"
#include <math.h>

#define SCREEN_W            320U
#define SCREEN_H            240U

#define TOP_LINE_Y          10U
#define BOTTOM_LINE_Y       233U

#define SCREEN_TIME         0U
#define SCREEN_TEMP         1U
#define SCREEN_ATT          2U
#define SCREEN_GAIT         3U
#define SCREEN_COUNT        4U

/* 时间界面布局（横屏 320x240） */
#define TIME_TITLE_Y        14U
#define TIME_UNDERLINE_Y    42U
#define TIME_CLOCK_Y        47U
#define TIME_CLOCK_BOX_Y    45U
#define TIME_CLOCK_BOX_H    52U
#define TIME_DATE_Y         102U
#define TIME_WEEK_Y         141U

/* 温湿度界面布局（横屏 320x240：左侧标签 + 右侧大数字，上下两行） */
#define TEMP_TITLE_Y        12U
#define TEMP_UNDERLINE_Y    40U
#define TEMP_LABEL_Y        57U
#define TEMP_VALUE_Y        46U
#define TEMP_VALUE_BOX_Y    44U
#define VALUE_BOX_H         52U
#define VALUE_AREA_X        92U
#define TEMP_DIVIDER_Y      100U
#define HUMI_LABEL_Y        117U
#define HUMI_VALUE_Y        106U
#define HUMI_VALUE_BOX_Y    104U
#define TEMP_LABEL_X        24U
#define TEMP_BAR_X          12U
#define STATUS_Y            169U
#define HINT_Y              198U

/* 姿态界面布局（横屏 320x240：俯仰 / 横滚两行大角度 + 一行芯片温度） */
#define ATT_TITLE_Y         8U
#define ATT_UNDERLINE_Y     35U
#define ATT_PITCH_BOX_Y     38U
#define ATT_PITCH_VALUE_Y   40U
#define ATT_PITCH_LABEL_Y   51U
#define ATT_DIVIDER_Y       94U
#define ATT_ROLL_BOX_Y      97U
#define ATT_ROLL_VALUE_Y    99U
#define ATT_ROLL_LABEL_Y    110U
#define ATT_TEMP_Y          151U
#define ATT_STATUS_Y        177U
#define ATT_HINT_Y          204U
#define ATT_LABEL_X         24U
#define ATT_BAR_X           12U

/* 步态界面布局（横屏 320x240：步数 / 步频两行大数字 + 步态状态行） */
#define GAIT_TITLE_Y        8U
#define GAIT_UNDERLINE_Y    35U
#define GAIT_STEP_BOX_Y     38U
#define GAIT_STEP_VALUE_Y   40U
#define GAIT_STEP_LABEL_Y   51U
#define GAIT_DIVIDER_Y      92U
#define GAIT_CAD_BOX_Y      95U
#define GAIT_CAD_VALUE_Y    97U
#define GAIT_CAD_LABEL_Y    108U
#define GAIT_CAD_UNIT_Y     108U
#define GAIT_SLASH_Y        114U
#define GAIT_STATE_Y        160U
#define GAIT_STATUS_Y       190U
#define GAIT_SLASH_W        8U

/* 步态状态 */
#define GAIT_STAND          0U      /* 静止 */
#define GAIT_WALK           1U      /* 行走 */
#define GAIT_RUN            2U      /* 跑步 */

/* 设备自检状态 */
#define ST_SEARCH           0U      /* 上电后等待首次读传感器 */
#define ST_OK               1U      /* 传感器通信正常 */
#define ST_NO_SENSOR        2U      /* 未接传感器 / 读取失败 */

#define DOT_SIZE            10U

#define RGB565(r, g, b)     (uint16_t)((((r) & 0xF8U) << 8) | (((g) & 0xFCU) << 3) | ((b) >> 3))

#define COL_TITLE           RGB565(235U, 248U, 255U)
#define COL_LABEL           RGB565(150U, 205U, 255U)
#define COL_HINT            RGB565(105U, 135U, 195U)
#define COL_TIME            RGB565(110U, 235U, 255U)
#define COL_TEMP            RGB565(255U, 180U, 95U)
#define COL_HUMI            RGB565(110U, 225U, 255U)
#define COL_DATE            RGB565(205U, 235U, 255U)
#define COL_WEEK            RGB565(170U, 215U, 255U)
#define COL_STATUS_OK       RGB565(80U, 240U, 150U)
#define COL_STATUS_WARN     RGB565(255U, 200U, 80U)
#define COL_STATUS_ERR      RGB565(255U, 120U, 100U)
#define COL_DOT_OK          RGB565(70U, 235U, 140U)
#define COL_DOT_OK_DIM      RGB565(30U, 130U, 80U)
#define COL_DOT_WARN        RGB565(255U, 195U, 70U)
#define COL_DOT_ERR         RGB565(255U, 110U, 95U)

#define DATE_DASH_ADV       10U

#define COL_ATT_TEMP        RGB565(205U, 235U, 255U)

static uint8_t s_screen = SCREEN_TIME;
static RTC_DateTime_TypeDef s_dt;
static DHT11_Data_TypeDef s_dht;
static uint8_t s_dht_valid = 0U;
static uint8_t s_dht_pin_idx = 0U;
static uint8_t s_dht_skip = 0U;
static uint8_t s_dht_status = ST_SEARCH;
static uint8_t s_mpu_status = ST_SEARCH;
static uint8_t s_mpu_valid = 0U;
static uint8_t s_mpu_changed = 0U;
static uint8_t s_gait_changed = 0U;
static int16_t s_pitch10 = 0;
static int16_t s_roll10 = 0;
static int16_t s_temp10 = 0;

/* 步态 / 计步算法状态 */
static uint32_t s_step_count = 0U;
static uint16_t s_cadence = 0U;             /* 步/分钟 */
static uint8_t s_gait_state = GAIT_STAND;
static float s_mag_lp = 1.0f;               /* 加速度模长低通滤波值 */
static float s_mag_base = 1.0f;             /* 缓慢跟踪的基准（重力+姿态分量） */
static uint8_t s_gait_init = 0U;
static uint8_t s_gait_armed = 1U;           /* 峰值检测：等待下一次上升沿 */
static uint32_t s_last_step_ms = 0U;
static uint16_t s_step_interval_ms = 600U;
static uint16_t s_dot_x = 0U;
static uint16_t s_dot_y = 0U;

/* DHT11 候选数据引脚：优先板载接口 PE6，其次 PC4 / PC13；PB6 被 MPU6050 的 I2C SCL 占用，放最后 */
typedef struct
{
    GPIO_TypeDef *port;
    uint16_t      pin;
} DhtPinTypeDef;

static const DhtPinTypeDef s_dht_pins[4] = {
    { GPIOE, GPIO_Pin_6  },
    { GPIOC, GPIO_Pin_4  },
    { GPIOC, GPIO_Pin_13 },
    { GPIOB, GPIO_Pin_6  },
};

/* 0=星期日, 1=星期一 ... 6=星期六 对应的中文字形索引 */
static const uint8_t s_week_cn[7] = {
    CN_RI, CN_YI, CN_ER, CN_SAN, CN_SI, CN_WU, CN_LIU
};

static const uint8_t s_title_time[2]   = { CN_SHI, CN_JIAN };
static const uint8_t s_title_temp[3]   = { CN_WEN, CN_SHI2, CN_DU };
static const uint8_t s_label_temp[2]   = { CN_WEN, CN_DU };
static const uint8_t s_label_humi[2]   = { CN_SHI2, CN_DU };
static const uint8_t s_hint_switch[6]  = { CN_QING, CN_CHU, CN_PING, CN_MU, CN_QIE, CN_HUAN };
static const uint8_t s_week_prefix[2]  = { CN_XING, CN_QI };
static const uint8_t s_status_label[2] = { CN_ZHUANG, CN_TAI };
static const uint8_t s_status_search[3] = { CN_JIAN2, CN_CE, CN_ZHONG };
static const uint8_t s_status_ok[2]    = { CN_ZHENG, CN_CHANG };
static const uint8_t s_status_missing[5] = { CN_WEI, CN_JIE, CN_CHUAN, CN_GAN, CN_QI2 };
static const uint8_t s_title_att[2]    = { CN_ZI, CN_TAI };
static const uint8_t s_label_pitch[2]  = { CN_FU, CN_YANG };
static const uint8_t s_label_roll[2]   = { CN_HENG, CN_GUN };
static const uint8_t s_label_chip[4]   = { CN_XIN, CN_PIAN, CN_WEN, CN_DU };
static const uint8_t s_title_gait[2]   = { CN_BU, CN_TAI };
static const uint8_t s_label_steps[2]  = { CN_BU, CN_SHU };
static const uint8_t s_label_cad[2]    = { CN_PIN, CN_FEN };
static const uint8_t s_unit_bu[1]      = { CN_BU };
static const uint8_t s_unit_fen[1]     = { CN_FEN };
static const uint8_t s_gait_stand[2]   = { CN_JING, CN_ZHI };
static const uint8_t s_gait_walk[2]    = { CN_XING2, CN_ZOU };
static const uint8_t s_gait_run[2]     = { CN_PAO, CN_BU };

/* ---------------- 背景与基本绘图 ---------------- */

static uint16_t BackgroundColor(uint32_t y)
{
    uint32_t t256 = (y * 256U) / (SCREEN_H - 1U);
    uint32_t r = 10U + (((40U - 10U) * t256) >> 8);
    uint32_t g = 22U - (((22U - 18U) * t256) >> 8);
    uint32_t b = 64U + (((92U - 64U) * t256) >> 8);

    return RGB565(r, g, b);
}

static void FillBgRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
    uint16_t r, c;

    ILI9341_SetWindow(x, y, (uint16_t)(x + w - 1U), (uint16_t)(y + h - 1U));
    for (r = 0U; r < h; r++)
    {
        uint16_t bg = BackgroundColor((uint32_t)y + r);
        for (c = 0U; c < w; c++)
        {
            ILI9341_WritePixel(bg);
        }
    }
}

static void FillSolidRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    uint32_t total = (uint32_t)w * h;

    ILI9341_SetWindow(x, y, (uint16_t)(x + w - 1U), (uint16_t)(y + h - 1U));
    while (total--)
    {
        ILI9341_WritePixel(color);
    }
}

/* 水平青色渐变线：越靠中间越亮，两端渐隐 */
static void DrawGlowLine(uint16_t y, uint16_t half_w, uint8_t h)
{
    uint16_t row, i;
    uint16_t x0 = (uint16_t)(SCREEN_W / 2U - half_w);

    for (row = 0U; row < h; row++)
    {
        ILI9341_SetWindow(x0, (uint16_t)(y + row),
                          (uint16_t)(SCREEN_W / 2U + half_w - 1U), (uint16_t)(y + row));
        for (i = 0U; i < (uint16_t)(2U * half_w); i++)
        {
            int32_t  d = (int32_t)i - (int32_t)half_w;
            uint32_t dist = (d < 0) ? (uint32_t)(-d) : (uint32_t)d;
            uint32_t n = (uint32_t)half_w - dist;
            uint32_t k2 = (n * n * 256U) / ((uint32_t)half_w * (uint32_t)half_w);
            uint32_t r = 16U + (((60U - 16U) * k2) >> 8);
            uint32_t g = 40U + (((210U - 40U) * k2) >> 8);
            uint32_t b = 80U + (((255U - 80U) * k2) >> 8);

            ILI9341_WritePixel(RGB565(r, g, b));
        }
    }
}

static void DrawBackdrop(void)
{
    uint16_t x, y;

    ILI9341_SetWindow(0U, 0U, SCREEN_W - 1U, SCREEN_H - 1U);
    for (y = 0U; y < SCREEN_H; y++)
    {
        uint16_t bg = BackgroundColor(y);
        for (x = 0U; x < SCREEN_W; x++)
        {
            ILI9341_WritePixel(bg);
        }
    }

    DrawGlowLine(TOP_LINE_Y, 120U, 1U);
    DrawGlowLine(BOTTOM_LINE_Y, 120U, 1U);
}

/* 绘制一个 1bpp 字形：墨迹画 fg，空白处补上当前行的背景渐变色 */
static void DrawGlyph(const UI_Glyph *g, uint8_t gh, uint16_t x, uint16_t y, uint16_t fg)
{
    uint16_t row, col;

    ILI9341_SetWindow(x, y, (uint16_t)(x + g->w - 1U), (uint16_t)(y + gh - 1U));
    for (row = 0U; row < gh; row++)
    {
        const uint8_t *line = g->bits + (uint32_t)row * g->rb;
        uint16_t bg = BackgroundColor((uint32_t)y + row);

        for (col = 0U; col < g->w; col++)
        {
            uint8_t ink = (uint8_t)((line[col >> 3] >> (7U - (col & 7U))) & 0x01U);
            ILI9341_WritePixel((ink != 0U) ? fg : bg);
        }
    }
}

/* ---------------- 大号数字/符号 ---------------- */

static uint16_t BigAdvance(uint8_t idx)
{
    if (idx <= BIG_9)
    {
        return FONT_BIG_DIGIT_CELL;
    }
    if (idx == BIG_COLON)
    {
        return FONT_BIG_COLON_ADV;
    }
    if (idx == BIG_DOT)
    {
        return FONT_BIG_DOT_ADV;
    }
    if (idx == BIG_DEG)
    {
        return FONT_BIG_DEG_ADV;
    }
    return (uint16_t)(Font_Big[idx].w + 1U);
}

static uint16_t BigStringWidth(const uint8_t *idx, uint8_t len)
{
    uint16_t total = 0U;
    uint8_t i;

    for (i = 0U; i < len; i++)
    {
        total = (uint16_t)(total + BigAdvance(idx[i]));
    }
    return total;
}

static void DrawBigString(uint16_t x, uint16_t y, const uint8_t *idx, uint8_t len, uint16_t fg)
{
    uint8_t i;

    for (i = 0U; i < len; i++)
    {
        uint8_t id = idx[i];
        const UI_Glyph *g = &Font_Big[id];
        uint16_t adv = BigAdvance(id);
        uint16_t dx;

        if ((id <= BIG_9) || (id == BIG_COLON) || (id == BIG_DOT) || (id == BIG_DEG))
        {
            dx = (uint16_t)(x + (adv - g->w) / 2U);     /* 在字格内水平居中 */
        }
        else
        {
            dx = x;
        }
        DrawGlyph(g, FONT_BIG_H, dx, y, fg);
        x = (uint16_t)(x + adv);
    }
}

/* ---------------- 中文字符串 ---------------- */

static uint16_t CnStringWidth(const uint8_t *idx, uint8_t len)
{
    uint16_t total = 0U;
    uint8_t i;

    for (i = 0U; i < len; i++)
    {
        total = (uint16_t)(total + Font_Cn[idx[i]].w);
    }
    if (len > 0U)
    {
        total = (uint16_t)(total + (uint16_t)(len - 1U) * FONT_CN_GAP);
    }
    return total;
}

static uint16_t DrawCnRun(uint16_t x, uint16_t y, const uint8_t *idx, uint8_t len, uint16_t fg)
{
    uint8_t i;

    for (i = 0U; i < len; i++)
    {
        const UI_Glyph *g = &Font_Cn[idx[i]];
        DrawGlyph(g, FONT_CN_H, x, y, fg);
        x = (uint16_t)(x + g->w + FONT_CN_GAP);
    }
    return x;
}

static void DrawCnCentered(uint16_t y, const uint8_t *idx, uint8_t len, uint16_t fg)
{
    uint16_t x = (uint16_t)((SCREEN_W - CnStringWidth(idx, len)) / 2U);
    (void)DrawCnRun(x, y, idx, len, fg);
}

/* ---------------- 设备自检状态栏（随当前界面显示对应传感器的状态） ---------------- */

static uint8_t ActiveStatus(void)
{
    if ((s_screen == SCREEN_ATT) || (s_screen == SCREEN_GAIT))
    {
        return s_mpu_status;
    }
    return s_dht_status;
}

static uint16_t StatusRowY(void)
{
    if (s_screen == SCREEN_ATT)
    {
        return ATT_STATUS_Y;
    }
    if (s_screen == SCREEN_GAIT)
    {
        return GAIT_STATUS_Y;
    }
    return STATUS_Y;
}

static void DrawStatusDot(uint8_t dim)
{
    uint16_t color;
    uint16_t r, c;
    uint8_t st = ActiveStatus();

    if (st == ST_OK)
    {
        color = (dim != 0U) ? COL_DOT_OK_DIM : COL_DOT_OK;
    }
    else if (st == ST_NO_SENSOR)
    {
        color = COL_DOT_ERR;
    }
    else
    {
        color = COL_DOT_WARN;
    }

    ILI9341_SetWindow(s_dot_x, s_dot_y,
                      (uint16_t)(s_dot_x + DOT_SIZE - 1U),
                      (uint16_t)(s_dot_y + DOT_SIZE - 1U));
    for (r = 0U; r < DOT_SIZE; r++)
    {
        int32_t dy = (int32_t)(2U * r) - (int32_t)(DOT_SIZE - 1U);
        uint16_t bg = BackgroundColor((uint32_t)s_dot_y + r);
        for (c = 0U; c < DOT_SIZE; c++)
        {
            int32_t dx = (int32_t)(2U * c) - (int32_t)(DOT_SIZE - 1U);
            ILI9341_WritePixel(((dx * dx + dy * dy) <= 96) ? color : bg);
        }
    }
}

static void DrawStatusRow(void)
{
    const uint8_t *val;
    uint8_t vlen;
    uint8_t st = ActiveStatus();
    uint16_t vcol;
    uint16_t sy = StatusRowY();
    uint16_t lw, vw, total, x;

    if (st == ST_OK)
    {
        val = s_status_ok;
        vlen = 2U;
        vcol = COL_STATUS_OK;
    }
    else if (st == ST_NO_SENSOR)
    {
        val = s_status_missing;
        vlen = 5U;
        vcol = COL_STATUS_ERR;
    }
    else
    {
        val = s_status_search;
        vlen = 3U;
        vcol = COL_STATUS_WARN;
    }

    lw = CnStringWidth(s_status_label, 2U);
    vw = CnStringWidth(val, vlen);
    total = (uint16_t)(DOT_SIZE + 7U + lw + 8U + vw);
    x = (uint16_t)((SCREEN_W - total) / 2U);

    FillBgRect(0U, sy, SCREEN_W, FONT_CN_H);
    s_dot_x = x;
    s_dot_y = (uint16_t)(sy + (FONT_CN_H - DOT_SIZE) / 2U);
    DrawStatusDot(0U);

    x = (uint16_t)(x + DOT_SIZE + 7U);
    x = DrawCnRun(x, sy, s_status_label, 2U, COL_LABEL);
    (void)DrawCnRun((uint16_t)(x + 6U), sy, val, vlen, vcol);
}

static void SetDhtStatus(uint8_t st)
{
    if (s_dht_status != st)
    {
        s_dht_status = st;
        if ((s_screen != SCREEN_ATT) && (s_screen != SCREEN_GAIT))
        {
            DrawStatusRow();
        }
    }
}

static void SetMpuStatus(uint8_t st)
{
    if (s_mpu_status != st)
    {
        s_mpu_status = st;
        if ((s_screen == SCREEN_ATT) || (s_screen == SCREEN_GAIT))
        {
            DrawStatusRow();
        }
    }
}

/* ---------------- 日期（16x32 数字点阵，来自 font_zhangyang） ---------------- */

static void DrawDateDigit(uint16_t x, uint16_t y, uint8_t d, uint16_t fg)
{
    uint16_t row, col;
    const uint8_t *glyph = Font_Digit[d];

    ILI9341_SetWindow(x, y, (uint16_t)(x + FONT_DIGIT_W - 1U), (uint16_t)(y + FONT_DIGIT_H - 1U));
    for (row = 0U; row < FONT_DIGIT_H; row++)
    {
        const uint8_t *line = glyph + (uint32_t)row * FONT_DIGIT_ROW_BYTES;
        uint16_t bg = BackgroundColor((uint32_t)y + row);

        for (col = 0U; col < FONT_DIGIT_W; col++)
        {
            uint8_t ink = (uint8_t)((line[col >> 3] >> (7U - (col & 7U))) & 0x01U);
            ILI9341_WritePixel((ink != 0U) ? fg : bg);
        }
    }
}

static void DrawDateLine(const RTC_DateTime_TypeDef *dt, uint16_t y, uint16_t fg)
{
    uint8_t seq[10];
    uint16_t total, x, i;
    uint16_t year = dt->year;

    seq[0] = (uint8_t)((year / 1000U) % 10U);
    seq[1] = (uint8_t)((year / 100U) % 10U);
    seq[2] = (uint8_t)((year / 10U) % 10U);
    seq[3] = (uint8_t)(year % 10U);
    seq[4] = 0xFFU;                         /* '-' 横杠 */
    seq[5] = (uint8_t)(dt->month / 10U);
    seq[6] = (uint8_t)(dt->month % 10U);
    seq[7] = 0xFFU;
    seq[8] = (uint8_t)(dt->day / 10U);
    seq[9] = (uint8_t)(dt->day % 10U);

    total = (uint16_t)(8U * FONT_DIGIT_CELL_W + 2U * DATE_DASH_ADV);
    x = (uint16_t)((SCREEN_W - total) / 2U);

    for (i = 0U; i < 10U; i++)
    {
        if (seq[i] == 0xFFU)
        {
            FillSolidRect((uint16_t)(x + 1U), (uint16_t)(y + 15U), 8U, 4U, fg);
            x = (uint16_t)(x + DATE_DASH_ADV);
        }
        else
        {
            DrawDateDigit((uint16_t)(x + 1U), (uint16_t)(y + 1U), seq[i], fg);
            x = (uint16_t)(x + FONT_DIGIT_CELL_W);
        }
    }
}

/* ---------------- 界面 1：时间 ---------------- */

static void DrawTimeClock(void)
{
    uint8_t idx[8];
    uint16_t x;

    idx[0] = (uint8_t)(s_dt.hour / 10U);
    idx[1] = (uint8_t)(s_dt.hour % 10U);
    idx[2] = BIG_COLON;
    idx[3] = (uint8_t)(s_dt.min / 10U);
    idx[4] = (uint8_t)(s_dt.min % 10U);
    idx[5] = BIG_COLON;
    idx[6] = (uint8_t)(s_dt.sec / 10U);
    idx[7] = (uint8_t)(s_dt.sec % 10U);

    FillBgRect(0U, TIME_CLOCK_BOX_Y, SCREEN_W, TIME_CLOCK_BOX_H);
    x = (uint16_t)((SCREEN_W - BigStringWidth(idx, 8U)) / 2U);
    DrawBigString(x, TIME_CLOCK_Y, idx, 8U, COL_TIME);
}

static void DrawWeekday(uint16_t y)
{
    uint8_t idx[3];
    uint16_t total, x;
    uint8_t i;

    idx[0] = s_week_prefix[0];
    idx[1] = s_week_prefix[1];
    idx[2] = s_week_cn[s_dt.week % 7U];

    total = (uint16_t)(CnStringWidth(idx, 3U));
    x = (uint16_t)((SCREEN_W - total) / 2U);
    for (i = 0U; i < 3U; i++)
    {
        const UI_Glyph *g = &Font_Cn[idx[i]];
        DrawGlyph(g, FONT_CN_H, x, y, COL_WEEK);
        x = (uint16_t)(x + g->w + FONT_CN_GAP);
    }
}

static void DrawTimeScreen(void)
{
    DrawBackdrop();

    DrawCnCentered(TIME_TITLE_Y, s_title_time, 2U, COL_TITLE);
    DrawGlowLine(TIME_UNDERLINE_Y, 28U, 2U);

    DrawTimeClock();
    DrawDateLine(&s_dt, TIME_DATE_Y, COL_DATE);
    DrawWeekday(TIME_WEEK_Y);

    DrawStatusRow();
    DrawCnCentered(HINT_Y, s_hint_switch, 6U, COL_HINT);
}

/* ---------------- 界面 2：温湿度 ---------------- */

static void DrawTempValues(void)
{
    uint8_t idx[8];
    uint8_t n, ti, td, hi;
    uint16_t x;

    /* ---- 温度值 ---- */
    FillBgRect(VALUE_AREA_X, TEMP_VALUE_BOX_Y, (uint16_t)(SCREEN_W - VALUE_AREA_X), VALUE_BOX_H);
    n = 0U;
    if (s_dht_valid != 0U)
    {
        ti = (s_dht.temp_int > 99U) ? 99U : s_dht.temp_int;
        td = (s_dht.temp_dec <= 9U) ? s_dht.temp_dec : 0U;
        if (ti >= 10U)
        {
            idx[n++] = (uint8_t)(ti / 10U);
        }
        idx[n++] = (uint8_t)(ti % 10U);
        idx[n++] = BIG_DOT;
        idx[n++] = td;
        idx[n++] = BIG_DEG;
        idx[n++] = BIG_C;
    }
    else
    {
        idx[n++] = BIG_MINUS;
        idx[n++] = BIG_MINUS;
        idx[n++] = BIG_DEG;
        idx[n++] = BIG_C;
    }
    x = (uint16_t)(VALUE_AREA_X + ((SCREEN_W - VALUE_AREA_X) - BigStringWidth(idx, n)) / 2U);
    DrawBigString(x, TEMP_VALUE_Y, idx, n, COL_TEMP);

    /* ---- 湿度值 ---- */
    FillBgRect(VALUE_AREA_X, HUMI_VALUE_BOX_Y, (uint16_t)(SCREEN_W - VALUE_AREA_X), VALUE_BOX_H);
    n = 0U;
    if (s_dht_valid != 0U)
    {
        hi = (s_dht.humi_int > 99U) ? 99U : s_dht.humi_int;
        if (hi >= 10U)
        {
            idx[n++] = (uint8_t)(hi / 10U);
        }
        idx[n++] = (uint8_t)(hi % 10U);
        idx[n++] = BIG_PERCENT;
    }
    else
    {
        idx[n++] = BIG_MINUS;
        idx[n++] = BIG_MINUS;
        idx[n++] = BIG_PERCENT;
    }
    x = (uint16_t)(VALUE_AREA_X + ((SCREEN_W - VALUE_AREA_X) - BigStringWidth(idx, n)) / 2U);
    DrawBigString(x, HUMI_VALUE_Y, idx, n, COL_HUMI);
}

static void DrawTempScreen(void)
{
    DrawBackdrop();

    DrawCnCentered(TEMP_TITLE_Y, s_title_temp, 3U, COL_TITLE);
    DrawGlowLine(TEMP_UNDERLINE_Y, 28U, 2U);

    /* 温度标题行：左侧小色条 + “温度” */
    FillSolidRect(TEMP_BAR_X, (uint16_t)(TEMP_LABEL_Y + 5U), 4U, 16U, COL_TEMP);
    {
        uint16_t x = TEMP_LABEL_X;
        uint8_t i;
        for (i = 0U; i < 2U; i++)
        {
            const UI_Glyph *g = &Font_Cn[s_label_temp[i]];
            DrawGlyph(g, FONT_CN_H, x, TEMP_LABEL_Y, COL_LABEL);
            x = (uint16_t)(x + g->w + FONT_CN_GAP);
        }
    }

    /* 湿度标题行：左侧小色条 + “湿度” */
    FillSolidRect(TEMP_BAR_X, (uint16_t)(HUMI_LABEL_Y + 5U), 4U, 16U, COL_HUMI);
    {
        uint16_t x = TEMP_LABEL_X;
        uint8_t i;
        for (i = 0U; i < 2U; i++)
        {
            const UI_Glyph *g = &Font_Cn[s_label_humi[i]];
            DrawGlyph(g, FONT_CN_H, x, HUMI_LABEL_Y, COL_LABEL);
            x = (uint16_t)(x + g->w + FONT_CN_GAP);
        }
    }

    DrawGlowLine(TEMP_DIVIDER_Y, 110U, 2U);
    DrawTempValues();
    DrawStatusRow();
    DrawCnCentered(HINT_Y, s_hint_switch, 6U, COL_HINT);
}

/* ---------------- 界面 3：姿态（MPU6050） ---------------- */

static uint16_t MidAdvance(uint8_t idx)
{
    if (idx <= MID_9)
    {
        return FONT_MID_DIGIT_CELL;
    }
    if (idx == MID_DOT)
    {
        return FONT_MID_DOT_ADV;
    }
    if (idx == MID_MINUS)
    {
        return FONT_MID_MINUS_ADV;
    }
    if (idx == MID_DEG)
    {
        return FONT_MID_DEG_ADV;
    }
    return (uint16_t)(Font_Mid[idx].w + 1U);
}

static uint16_t MidStringWidth(const uint8_t *idx, uint8_t len)
{
    uint16_t total = 0U;
    uint8_t i;

    for (i = 0U; i < len; i++)
    {
        total = (uint16_t)(total + MidAdvance(idx[i]));
    }
    return total;
}

static void DrawMidString(uint16_t x, uint16_t y, const uint8_t *idx, uint8_t len, uint16_t fg)
{
    uint8_t i;

    for (i = 0U; i < len; i++)
    {
        uint8_t id = idx[i];
        const UI_Glyph *g = &Font_Mid[id];
        uint16_t adv = MidAdvance(id);
        uint16_t dx;

        if ((id <= MID_9) || (id == MID_DOT) || (id == MID_MINUS) || (id == MID_DEG))
        {
            dx = (uint16_t)(x + (adv - g->w) / 2U);
        }
        else
        {
            dx = x;
        }
        DrawGlyph(g, FONT_MID_H, dx, y, fg);
        x = (uint16_t)(x + adv);
    }
}

/* 画一个俯仰/横滚角度值（0.1° 为单位），无效时显示 --° */
static void DrawAttAngleValue(uint16_t box_y, uint16_t val_y, int16_t t10, uint16_t color)
{
    uint8_t idx[8];
    uint8_t n = 0U;
    uint16_t x;
    int32_t v;
    uint16_t deg;
    uint8_t dec;

    FillBgRect(VALUE_AREA_X, box_y, (uint16_t)(SCREEN_W - VALUE_AREA_X), VALUE_BOX_H);

    if (s_mpu_valid == 0U)
    {
        idx[n++] = BIG_MINUS;
        idx[n++] = BIG_MINUS;
        idx[n++] = BIG_DEG;
    }
    else
    {
        v = t10;
        if (v < 0)
        {
            idx[n++] = BIG_MINUS;
            v = -v;
        }
        if (v > 1800)
        {
            v = 1800;
        }
        deg = (uint16_t)(v / 10);
        dec = (uint8_t)(v % 10);
        if (deg >= 100U)
        {
            idx[n++] = (uint8_t)(deg / 100U);
        }
        if (deg >= 10U)
        {
            idx[n++] = (uint8_t)((deg / 10U) % 10U);
        }
        idx[n++] = (uint8_t)(deg % 10U);
        idx[n++] = BIG_DOT;
        idx[n++] = dec;
        idx[n++] = BIG_DEG;
    }
    x = (uint16_t)(VALUE_AREA_X + ((SCREEN_W - VALUE_AREA_X) - BigStringWidth(idx, n)) / 2U);
    DrawBigString(x, val_y, idx, n, color);
}

/* 6050 芯片温度行：“芯片温度 26.6°C” */
static void DrawAttTemp(void)
{
    uint8_t idx[8];
    uint8_t n = 0U;
    uint16_t lw, vw, total, x, yoff;
    int32_t v;
    uint16_t deg;
    uint8_t dec;

    FillBgRect(0U, ATT_TEMP_Y, SCREEN_W, FONT_CN_H);

    if (s_mpu_valid == 0U)
    {
        idx[n++] = MID_MINUS;
        idx[n++] = MID_MINUS;
        idx[n++] = MID_DEG;
        idx[n++] = MID_C;
    }
    else
    {
        v = s_temp10;
        if (v < 0)
        {
            idx[n++] = MID_MINUS;
            v = -v;
        }
        if (v > 999)
        {
            v = 999;
        }
        deg = (uint16_t)(v / 10);
        dec = (uint8_t)(v % 10);
        if (deg >= 10U)
        {
            idx[n++] = (uint8_t)(deg / 10U);
        }
        idx[n++] = (uint8_t)(deg % 10U);
        idx[n++] = MID_DOT;
        idx[n++] = dec;
        idx[n++] = MID_DEG;
        idx[n++] = MID_C;
    }

    lw = CnStringWidth(s_label_chip, 4U);
    vw = MidStringWidth(idx, n);
    total = (uint16_t)(lw + 8U + vw);
    x = (uint16_t)((SCREEN_W - total) / 2U);
    (void)DrawCnRun(x, ATT_TEMP_Y, s_label_chip, 4U, COL_LABEL);
    yoff = (uint16_t)(ATT_TEMP_Y + (FONT_CN_H - FONT_MID_H) / 2U);
    DrawMidString((uint16_t)(x + lw + 8U), yoff, idx, n, COL_ATT_TEMP);
}

static void DrawAttValues(void)
{
    DrawAttAngleValue(ATT_PITCH_BOX_Y, ATT_PITCH_VALUE_Y, s_pitch10, COL_TEMP);
    DrawAttAngleValue(ATT_ROLL_BOX_Y, ATT_ROLL_VALUE_Y, s_roll10, COL_HUMI);
    DrawAttTemp();
}

static void DrawAttScreen(void)
{
    DrawBackdrop();

    DrawCnCentered(ATT_TITLE_Y, s_title_att, 2U, COL_TITLE);
    DrawGlowLine(ATT_UNDERLINE_Y, 28U, 2U);

    FillSolidRect(ATT_BAR_X, (uint16_t)(ATT_PITCH_LABEL_Y + 5U), 4U, 16U, COL_TEMP);
    (void)DrawCnRun(ATT_LABEL_X, ATT_PITCH_LABEL_Y, s_label_pitch, 2U, COL_LABEL);

    FillSolidRect(ATT_BAR_X, (uint16_t)(ATT_ROLL_LABEL_Y + 5U), 4U, 16U, COL_HUMI);
    (void)DrawCnRun(ATT_LABEL_X, ATT_ROLL_LABEL_Y, s_label_roll, 2U, COL_LABEL);

    DrawGlowLine(ATT_DIVIDER_Y, 110U, 2U);
    DrawAttValues();
    DrawStatusRow();
    DrawCnCentered(ATT_HINT_Y, s_hint_switch, 6U, COL_HINT);
    s_mpu_changed = 0U;
}

/* ---------------- 界面 4：步态（计步 / 步频 / 步态状态） ---------------- */

static void DrawGaitSlash(uint16_t x, uint16_t y, uint16_t color)
{
    uint16_t i;

    for (i = 0U; i < 14U; i++)
    {
        uint16_t px = (uint16_t)(x + ((13U - i) * (GAIT_SLASH_W - 2U)) / 13U);
        FillSolidRect(px, (uint16_t)(y + i), 2U, 1U, color);
    }
}

static void DrawGaitStepValue(void)
{
    uint8_t idx[8];
    uint8_t tmp[8];
    uint8_t n = 0U;
    uint8_t m = 0U;
    uint32_t v = s_step_count;
    uint16_t x;

    FillBgRect(VALUE_AREA_X, GAIT_STEP_BOX_Y, (uint16_t)(SCREEN_W - VALUE_AREA_X), VALUE_BOX_H);

    if (v > 99999U)
    {
        v = 99999U;
    }
    if (v == 0U)
    {
        idx[n++] = BIG_0;
    }
    else
    {
        while (v > 0U)
        {
            tmp[m++] = (uint8_t)(v % 10U);
            v /= 10U;
        }
        while (m > 0U)
        {
            m--;
            idx[n++] = tmp[m];
        }
    }
    x = (uint16_t)(VALUE_AREA_X + ((SCREEN_W - VALUE_AREA_X) - BigStringWidth(idx, n)) / 2U);
    DrawBigString(x, GAIT_STEP_VALUE_Y, idx, n, COL_TIME);
}

static void DrawGaitCadenceValue(void)
{
    uint8_t idx[8];
    uint8_t tmp[8];
    uint8_t n = 0U;
    uint8_t m = 0U;
    uint16_t v = s_cadence;
    uint16_t lw, unitw, total, x, tx;

    FillBgRect(VALUE_AREA_X, GAIT_CAD_BOX_Y, (uint16_t)(SCREEN_W - VALUE_AREA_X), VALUE_BOX_H);

    if (v == 0U)
    {
        idx[n++] = BIG_0;
    }
    else
    {
        while (v > 0U)
        {
            tmp[m++] = (uint8_t)(v % 10U);
            v /= 10U;
        }
        while (m > 0U)
        {
            m--;
            idx[n++] = tmp[m];
        }
    }

    lw = BigStringWidth(idx, n);
    unitw = (uint16_t)(CnStringWidth(s_unit_bu, 1U) + 2U + GAIT_SLASH_W + 2U + CnStringWidth(s_unit_fen, 1U));
    total = (uint16_t)(lw + 6U + unitw);
    x = (uint16_t)(VALUE_AREA_X + ((SCREEN_W - VALUE_AREA_X) - total) / 2U);

    DrawBigString(x, GAIT_CAD_VALUE_Y, idx, n, COL_TEMP);

    /* “步/分” 单位 */
    tx = DrawCnRun((uint16_t)(x + lw + 6U), GAIT_CAD_UNIT_Y, s_unit_bu, 1U, COL_LABEL);
    DrawGaitSlash((uint16_t)(tx + 1U), GAIT_SLASH_Y, COL_LABEL);
    (void)DrawCnRun((uint16_t)(tx + 1U + GAIT_SLASH_W + 1U), GAIT_CAD_UNIT_Y, s_unit_fen, 1U, COL_LABEL);
}

static void DrawGaitStateRow(void)
{
    const uint8_t *val;
    uint16_t col;
    uint16_t lw, vw, total, x;

    if (s_gait_state == GAIT_RUN)
    {
        val = s_gait_run;
        col = COL_TEMP;
    }
    else if (s_gait_state == GAIT_WALK)
    {
        val = s_gait_walk;
        col = COL_STATUS_OK;
    }
    else
    {
        val = s_gait_stand;
        col = COL_LABEL;
    }

    lw = CnStringWidth(s_status_label, 2U);
    vw = CnStringWidth(val, 2U);
    total = (uint16_t)(lw + 12U + vw);
    x = (uint16_t)((SCREEN_W - total) / 2U);

    FillBgRect(0U, GAIT_STATE_Y, SCREEN_W, FONT_CN_H);
    x = DrawCnRun(x, GAIT_STATE_Y, s_status_label, 2U, COL_LABEL);
    (void)DrawCnRun((uint16_t)(x + 8U), GAIT_STATE_Y, val, 2U, col);
}

static void DrawGaitValues(void)
{
    DrawGaitStepValue();
    DrawGaitCadenceValue();
    DrawGaitStateRow();
    s_gait_changed = 0U;
}

static void DrawGaitScreen(void)
{
    DrawBackdrop();

    DrawCnCentered(GAIT_TITLE_Y, s_title_gait, 2U, COL_TITLE);
    DrawGlowLine(GAIT_UNDERLINE_Y, 28U, 2U);

    FillSolidRect(ATT_BAR_X, (uint16_t)(GAIT_STEP_LABEL_Y + 5U), 4U, 16U, COL_TIME);
    (void)DrawCnRun(ATT_LABEL_X, GAIT_STEP_LABEL_Y, s_label_steps, 2U, COL_LABEL);

    FillSolidRect(ATT_BAR_X, (uint16_t)(GAIT_CAD_LABEL_Y + 5U), 4U, 16U, COL_TEMP);
    (void)DrawCnRun(ATT_LABEL_X, GAIT_CAD_LABEL_Y, s_label_cad, 2U, COL_LABEL);

    DrawGlowLine(GAIT_DIVIDER_Y, 110U, 2U);
    DrawGaitValues();
    DrawStatusRow();
    s_gait_changed = 0U;
}

/* ---------------- 数据刷新 ---------------- */

static void UpdateClockDisplay(void)
{
    RTC_DateTime_TypeDef now;

    RTC_GetDateTime(&now);

    if ((now.year != s_dt.year) || (now.month != s_dt.month) || (now.day != s_dt.day))
    {
        s_dt = now;
        if (s_screen == SCREEN_TIME)
        {
            DrawTimeScreen();           /* 跨天：日期/星期一起重画 */
        }
    }
    else if (now.sec != s_dt.sec)
    {
        s_dt = now;
        if (s_screen == SCREEN_TIME)
        {
            DrawTimeClock();            /* 只刷新表盘区域，避免整屏闪动 */
        }
        /* 状态点呼吸闪烁：每秒亮/暗交替，证明程序在正常运行 */
        DrawStatusDot((ActiveStatus() == ST_OK) ? (uint8_t)(s_dt.sec & 1U) : 0U);
    }
    else
    {
        /* 秒未变化，无需刷新 */
    }
}

static uint8_t DhtProbeAll(DHT11_Data_TypeDef *out)
{
    uint8_t k;

    for (k = 0U; k < 4U; k++)
    {
        DHT11_SetPin(s_dht_pins[k].port, s_dht_pins[k].pin);
        if (DHT11_Read(out) == DHT11_OK)
        {
            s_dht_pin_idx = k;
            return 1U;
        }
    }
    return 0U;
}

static void DhtUpdate(void)
{
    DHT11_Data_TypeDef d;
    uint8_t ok = 0U;

    if (s_dht_valid != 0U)
    {
        DHT11_SetPin(s_dht_pins[s_dht_pin_idx].port, s_dht_pins[s_dht_pin_idx].pin);
        if (DHT11_Read(&d) == DHT11_OK)
        {
            ok = 1U;
        }
        else
        {
            s_dht_valid = 0U;
            s_dht_skip = 0U;
        }
    }
    else
    {
        if (s_dht_skip > 0U)
        {
            s_dht_skip--;
        }
        else
        {
            ok = DhtProbeAll(&d);
            if (ok == 0U)
            {
                s_dht_skip = 4U;        /* 连续没找到时每 5 个周期（约 10s）再全扫一次 */
            }
        }
    }

    if (ok != 0U)
    {
        s_dht = d;
        s_dht_valid = 1U;
    }

    if (s_screen == SCREEN_TEMP)
    {
        DrawTempValues();
    }
    SetDhtStatus((s_dht_valid != 0U) ? ST_OK : ST_NO_SENSOR);
}

static int16_t FloatToTenth(float v)
{
    if (v >= 0.0f)
    {
        return (int16_t)(v * 10.0f + 0.5f);
    }
    return (int16_t)(v * 10.0f - 0.5f);
}

/* 计步 / 步态识别：每 20ms（50Hz）用一次加速度模长做峰值检测 */
static void Gait_Process(const MPU6050_Data_TypeDef *raw, uint32_t now_ms)
{
    float ax = (float)raw->ax / 16384.0f;
    float ay = (float)raw->ay / 16384.0f;
    float az = (float)raw->az / 16384.0f;
    float mag = sqrtf(ax * ax + ay * ay + az * az);
    float dyn;
    uint32_t dt;
    uint16_t new_cad;
    uint8_t new_state;

    if (s_gait_init == 0U)
    {
        s_gait_init = 1U;
        s_mag_lp = mag;
        s_mag_base = mag;
        s_gait_armed = 1U;
        s_last_step_ms = now_ms;
        s_step_interval_ms = 600U;
    }

    s_mag_lp += (mag - s_mag_lp) * 0.35f;           /* 低通滤波去毛刺 */
    s_mag_base += (s_mag_lp - s_mag_base) * 0.01f;  /* 缓慢跟踪重力基准 */
    dyn = s_mag_lp - s_mag_base;

    if (s_gait_armed != 0U)
    {
        if (dyn > 0.14f)                            /* 上冲过阈值：认定为一步 */
        {
            s_gait_armed = 0U;
            dt = now_ms - s_last_step_ms;
            if (dt >= 250U)                         /* 250ms 不应期，防抖 */
            {
                if (dt <= 1200U)
                {
                    s_step_interval_ms = (uint16_t)(((uint32_t)s_step_interval_ms * 3U + dt) / 4U);
                }
                else
                {
                    s_step_interval_ms = 600U;      /* 停顿后重新起步 */
                }
                s_step_count++;
                s_last_step_ms = now_ms;
                s_gait_changed = 1U;
            }
        }
    }
    else
    {
        if (dyn < 0.04f)                            /* 回落到低阈值以下后允许检测下一步 */
        {
            s_gait_armed = 1U;
        }
    }

    if ((s_step_count > 0U) && ((now_ms - s_last_step_ms) <= 2000U))
    {
        new_cad = (uint16_t)(60000U / (uint32_t)s_step_interval_ms);
        if (new_cad > 250U)
        {
            new_cad = 250U;
        }
        new_state = (new_cad >= 150U) ? GAIT_RUN : GAIT_WALK;
    }
    else
    {
        new_cad = 0U;
        new_state = GAIT_STAND;
    }

    if ((new_cad != s_cadence) || (new_state != s_gait_state))
    {
        s_cadence = new_cad;
        s_gait_state = new_state;
        s_gait_changed = 1U;
    }
}

/* 每 20ms 采一次 MPU6050：更新姿态角 + 送入计步算法 */
static void MpuSample(uint32_t now_ms)
{
    MPU6050_Data_TypeDef raw;
    MPU6050_Attitude_TypeDef att;
    int16_t p10, r10, t10;

    if (MPU6050_Read(&raw) != 0U)
    {
        MPU6050_CalcAttitude(&raw, &att);
        p10 = FloatToTenth(att.pitch);
        r10 = FloatToTenth(att.roll);
        t10 = FloatToTenth(att.temp_c);
        if ((s_mpu_valid == 0U) || (p10 != s_pitch10) || (r10 != s_roll10) || (t10 != s_temp10))
        {
            s_pitch10 = p10;
            s_roll10 = r10;
            s_temp10 = t10;
            s_mpu_valid = 1U;
            s_mpu_changed = 1U;
        }
        Gait_Process(&raw, now_ms);
        SetMpuStatus(ST_OK);
    }
    else
    {
        if (s_mpu_valid != 0U)
        {
            s_mpu_valid = 0U;
            s_mpu_changed = 1U;
        }
        if ((s_cadence != 0U) || (s_gait_state != GAIT_STAND))
        {
            s_cadence = 0U;
            s_gait_state = GAIT_STAND;
            s_gait_changed = 1U;
        }
        SetMpuStatus(ST_NO_SENSOR);
    }
}

/* 每 200ms 刷新一次当前界面上的姿态 / 步态数值（有变化才重画） */
static void MpuRefreshUI(void)
{
    if (s_screen == SCREEN_ATT)
    {
        if (s_mpu_changed != 0U)
        {
            s_mpu_changed = 0U;
            DrawAttValues();
        }
    }
    else if (s_screen == SCREEN_GAIT)
    {
        if (s_gait_changed != 0U)
        {
            DrawGaitValues();
        }
    }
    else
    {
        /* 其他界面不重画，变化标记保留到切屏时整屏重画 */
    }
}

static void ShowScreen(uint8_t scr)
{
    s_screen = scr;
    if (scr == SCREEN_TIME)
    {
        DrawTimeScreen();
    }
    else if (scr == SCREEN_TEMP)
    {
        DrawTempScreen();
    }
    else if (scr == SCREEN_ATT)
    {
        DrawAttScreen();
    }
    else
    {
        DrawGaitScreen();
    }
}

int main(void)
{
    uint32_t tick = 0U;
    uint32_t last_sec = 0U;
    uint32_t last_dht = 0U;
    uint32_t last_mpu = 0U;
    uint32_t last_mpu_ui = 0U;
    uint8_t  dht_started = 0U;
    uint8_t  mpu_init_ok = 0U;

    ILI9341_Init();
    Timebase_Init();
    Touch_Init();

    /* 先铺好背景立刻点亮背光，保证上电马上有画面；再初始化 RTC / 传感器并画内容 */
    DrawBackdrop();
    ILI9341_BackLight(1U);

    RTC_Init();
    DHT11_Init();
    if (MPU6050_Init() != 0U)
    {
        mpu_init_ok = 1U;
        MpuSample(0U);                  /* 先采一次，拿到初始姿态并初始化计步基准 */
    }
    else
    {
        s_mpu_status = ST_NO_SENSOR;
    }

    RTC_GetDateTime(&s_dt);
    DrawTimeScreen();

    while (1)
    {
        DelayMs(10U);
        tick++;

        /* 每 1 秒刷新一次走时 */
        if ((tick - last_sec) >= 100U)
        {
            last_sec += 100U;
            UpdateClockDisplay();
        }

        /* 上电 1 秒后再读第一次 DHT11（等传感器稳定），之后每 2 秒读一次 */
        if (dht_started == 0U)
        {
            if (tick >= 100U)
            {
                dht_started = 1U;
                last_dht = tick;
                DhtUpdate();
            }
        }
        else if ((tick - last_dht) >= 200U)
        {
            last_dht += 200U;
            DhtUpdate();
        }

        /* MPU6050：每 20ms（2 个 tick）采样一次，驱动姿态角与计步算法 */
        if ((mpu_init_ok != 0U) && ((tick - last_mpu) >= 2U))
        {
            last_mpu = tick;
            MpuSample((uint32_t)(tick * 10U));
        }

        /* 界面数值每 0.2 秒刷新一次（仅当在姿态/步态界面且有变化） */
        if ((mpu_init_ok != 0U) && ((tick - last_mpu_ui) >= 20U))
        {
            last_mpu_ui = tick;
            MpuRefreshUI();
        }

        /* 触摸任意位置循环切换界面：时间 -> 温湿度 -> 姿态 -> 步态 -> 时间 */
        if (Touch_Scan() != 0U)
        {
            ShowScreen((uint8_t)((s_screen + 1U) % SCREEN_COUNT));
        }
    }
}
