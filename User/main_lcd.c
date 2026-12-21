/*
 * 野火指南者（STM32F103VET6）+ 3.2 寸 ILI9341 触摸屏
 *
 * 功能：两个界面，触摸屏幕任意位置即可切换
 *   界面 1（时间）  ：年-月-日、星期、实时时钟 HH:MM:SS（片上 RTC，HSE/128 走时）
 *   界面 2（温湿度）：DHT11 温度（℃）与湿度（%RH），每 2 秒刷新一次
 *
 * 硬件资源（见 野火_指南者原理图_2020-05-06.pdf）：
 *   LCD    : FSMC 并口 240x320，背光 PD12 低电平点亮
 *   触摸   : XPT2046 电阻屏，PENIRQ = PE4（低电平表示触摸）
 *   DHT11  : 板载 DHT11/DS18B20 接口 DATA = PE6（另自动尝试 PB6 / PC4 / PC13 排针）
 *   RTC    : HSE/128 = 62500Hz 分频得到 1Hz；上电后从固件编译时刻走时
 */
#include "stm32f10x.h"
#include "bsp_ili9341.h"
#include "bsp_timebase.h"
#include "bsp_touch.h"
#include "bsp_rtc.h"
#include "bsp_dht11.h"
#include "font_ui.h"
#include "font_zhangyang.h"

#define SCREEN_W            240U
#define SCREEN_H            320U

#define TOP_LINE_Y          22U
#define BOTTOM_LINE_Y       297U

#define SCREEN_TIME         0U
#define SCREEN_TEMP         1U

/* 时间界面布局 */
#define TIME_TITLE_Y        40U
#define TIME_UNDERLINE_Y    74U
#define TIME_CLOCK_Y        92U
#define TIME_CLOCK_BOX_Y    90U
#define TIME_CLOCK_BOX_H    54U
#define TIME_DATE_Y         166U
#define TIME_WEEK_Y         212U

/* 温湿度界面布局 */
#define TEMP_TITLE_Y        32U
#define TEMP_UNDERLINE_Y    66U
#define TEMP_LABEL_Y        80U
#define TEMP_VALUE_Y        108U
#define TEMP_VALUE_BOX_Y    106U
#define VALUE_BOX_H         52U
#define TEMP_DIVIDER_Y      166U
#define HUMI_LABEL_Y        182U
#define HUMI_VALUE_Y        210U
#define HUMI_VALUE_BOX_Y    208U
#define HINT_Y              266U

#define RGB565(r, g, b)     (uint16_t)((((r) & 0xF8U) << 8) | (((g) & 0xFCU) << 3) | ((b) >> 3))

#define COL_TITLE           RGB565(235U, 248U, 255U)
#define COL_LABEL           RGB565(150U, 205U, 255U)
#define COL_HINT            RGB565(105U, 135U, 195U)
#define COL_TIME            RGB565(110U, 235U, 255U)
#define COL_TEMP            RGB565(255U, 180U, 95U)
#define COL_HUMI            RGB565(110U, 225U, 255U)
#define COL_DATE            RGB565(205U, 235U, 255U)
#define COL_WEEK            RGB565(170U, 215U, 255U)

#define DATE_DASH_ADV       10U

static uint8_t s_screen = SCREEN_TIME;
static RTC_DateTime_TypeDef s_dt;
static DHT11_Data_TypeDef s_dht;
static uint8_t s_dht_valid = 0U;
static uint8_t s_dht_pin_idx = 0U;
static uint8_t s_dht_skip = 0U;

/* DHT11 候选数据引脚：优先板载接口 PE6，其次排针 J11 上的 PB6 / PC4 / PC13 */
typedef struct
{
    GPIO_TypeDef *port;
    uint16_t      pin;
} DhtPinTypeDef;

static const DhtPinTypeDef s_dht_pins[4] = {
    { GPIOE, GPIO_Pin_6  },
    { GPIOB, GPIO_Pin_6  },
    { GPIOC, GPIO_Pin_4  },
    { GPIOC, GPIO_Pin_13 },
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

    DrawGlowLine(TOP_LINE_Y, 96U, 1U);
    DrawGlowLine(BOTTOM_LINE_Y, 96U, 1U);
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

static void DrawCnCentered(uint16_t y, const uint8_t *idx, uint8_t len, uint16_t fg)
{
    uint16_t x = (uint16_t)((SCREEN_W - CnStringWidth(idx, len)) / 2U);
    uint8_t i;

    for (i = 0U; i < len; i++)
    {
        const UI_Glyph *g = &Font_Cn[idx[i]];
        DrawGlyph(g, FONT_CN_H, x, y, fg);
        x = (uint16_t)(x + g->w + FONT_CN_GAP);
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

    DrawCnCentered(HINT_Y, s_hint_switch, 6U, COL_HINT);
}

/* ---------------- 界面 2：温湿度 ---------------- */

static void DrawTempValues(void)
{
    uint8_t idx[8];
    uint8_t n, ti, td, hi;
    uint16_t x;

    /* ---- 温度值 ---- */
    FillBgRect(0U, TEMP_VALUE_BOX_Y, SCREEN_W, VALUE_BOX_H);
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
    x = (uint16_t)((SCREEN_W - BigStringWidth(idx, n)) / 2U);
    DrawBigString(x, TEMP_VALUE_Y, idx, n, COL_TEMP);

    /* ---- 湿度值 ---- */
    FillBgRect(0U, HUMI_VALUE_BOX_Y, SCREEN_W, VALUE_BOX_H);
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
    x = (uint16_t)((SCREEN_W - BigStringWidth(idx, n)) / 2U);
    DrawBigString(x, HUMI_VALUE_Y, idx, n, COL_HUMI);
}

static void DrawTempScreen(void)
{
    DrawBackdrop();

    DrawCnCentered(TEMP_TITLE_Y, s_title_temp, 3U, COL_TITLE);
    DrawGlowLine(TEMP_UNDERLINE_Y, 28U, 2U);

    /* 温度标题行：左侧小色条 + “温度” */
    FillSolidRect(14U, (uint16_t)(TEMP_LABEL_Y + 5U), 4U, 16U, COL_TEMP);
    {
        uint16_t x = 28U;
        uint8_t i;
        for (i = 0U; i < 2U; i++)
        {
            const UI_Glyph *g = &Font_Cn[s_label_temp[i]];
            DrawGlyph(g, FONT_CN_H, x, TEMP_LABEL_Y, COL_LABEL);
            x = (uint16_t)(x + g->w + FONT_CN_GAP);
        }
    }

    /* 湿度标题行：左侧小色条 + “湿度” */
    FillSolidRect(14U, (uint16_t)(HUMI_LABEL_Y + 5U), 4U, 16U, COL_HUMI);
    {
        uint16_t x = 28U;
        uint8_t i;
        for (i = 0U; i < 2U; i++)
        {
            const UI_Glyph *g = &Font_Cn[s_label_humi[i]];
            DrawGlyph(g, FONT_CN_H, x, HUMI_LABEL_Y, COL_LABEL);
            x = (uint16_t)(x + g->w + FONT_CN_GAP);
        }
    }

    DrawGlowLine(TEMP_DIVIDER_Y, 64U, 2U);
    DrawTempValues();
    DrawCnCentered(HINT_Y, s_hint_switch, 6U, COL_HINT);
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
}

static void ShowScreen(uint8_t scr)
{
    s_screen = scr;
    if (scr == SCREEN_TIME)
    {
        DrawTimeScreen();
    }
    else
    {
        DrawTempScreen();
    }
}

int main(void)
{
    uint32_t tick = 0U;
    uint32_t last_sec = 0U;
    uint32_t last_dht = 0U;
    uint8_t  dht_started = 0U;

    ILI9341_Init();
    Timebase_Init();
    Touch_Init();

    /* 先铺好背景立刻点亮背光，保证上电马上有画面；再初始化 RTC / DHT11 并画内容 */
    DrawBackdrop();
    ILI9341_BackLight(1U);

    RTC_Init();
    DHT11_Init();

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

        /* 触摸任意位置切换界面 */
        if (Touch_Scan() != 0U)
        {
            ShowScreen((s_screen == SCREEN_TIME) ? SCREEN_TEMP : SCREEN_TIME);
        }
    }
}
