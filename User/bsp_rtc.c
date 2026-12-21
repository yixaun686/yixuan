#include "bsp_rtc.h"

#define RTC_BKP_MAGIC       0x4853U     /* 'H''S'：标记 RTC 已配置为 HSE/128 时钟源 */
#define DAYS_1970_TO_2000   10957L      /* 1970-01-01 到 2000-01-01 的天数 */

/* 固件编译时刻：没装纽扣电池时，上电后从这里开始走时 */
static const char s_build_date[] = __DATE__;    /* 例："Dec 21 2026" */
static const char s_build_time[] = __TIME__;    /* 例："15:42:07" */

static int32_t DaysFromCivil(int32_t y, uint32_t m, uint32_t d)
{
    int32_t  era;
    uint32_t yoe, doy, doe, mp;

    y -= (m <= 2U) ? 1 : 0;
    era  = (y >= 0 ? y : y - 399) / 400;
    yoe  = (uint32_t)(y - era * 400);
    mp   = (m > 2U) ? (m - 3U) : (m + 9U);
    doy  = (153U * mp + 2U) / 5U + d - 1U;
    doe  = yoe * 365U + yoe / 4U - yoe / 100U + doy;
    return era * 146097 + (int32_t)doe - 719468;
}

static void CivilFromDays(int32_t z, uint16_t *py, uint8_t *pm, uint8_t *pd)
{
    int32_t  era, y;
    uint32_t doe, yoe, doy, mp, d, m;

    z += 719468;
    era  = (z >= 0 ? z : z - 146096) / 146097;
    doe  = (uint32_t)(z - era * 146097);
    yoe  = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U;
    y    = (int32_t)yoe + era * 400;
    doy  = doe - (365U * yoe + yoe / 4U - yoe / 100U);
    mp   = (5U * doy + 2U) / 153U;
    d    = doy - (153U * mp + 2U) / 5U + 1U;
    m    = (mp < 10U) ? (mp + 3U) : (mp - 9U);
    y   += (m <= 2U) ? 1 : 0;

    *py = (uint16_t)y;
    *pm = (uint8_t)m;
    *pd = (uint8_t)d;
}

static uint8_t Parse2Digits(const char *p)
{
    uint8_t v = 0U;
    uint8_t n = 0U;

    while ((n < 2U) && (*p != '\0'))
    {
        if ((*p >= '0') && (*p <= '9'))
        {
            v = (uint8_t)(v * 10U + (uint8_t)(*p - '0'));
            n++;
        }
        p++;
    }
    return v;
}

static uint8_t MonthFromName(const char *p)
{
    static const char names[12][4] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };
    uint8_t m, i, match;

    for (m = 0U; m < 12U; m++)
    {
        match = 1U;
        for (i = 0U; i < 3U; i++)
        {
            if (p[i] != names[m][i])
            {
                match = 0U;
                break;
            }
        }
        if (match)
        {
            return (uint8_t)(m + 1U);
        }
    }
    return 1U;
}

/* 把 __DATE__/__TIME__ 转成 RTC 计数值（秒，自 2000-01-01 00:00:00 起） */
static uint32_t BuildCompileTime(void)
{
    uint16_t year;
    uint8_t  month, day, hour, min, sec;
    int32_t  days;
    const char *p;

    month = MonthFromName(s_build_date);
    p = s_build_date + 4;
    while (*p == ' ')
    {
        p++;
    }
    day = Parse2Digits(p);
    p = s_build_date + 7;
    year = (uint16_t)(Parse2Digits(p) * 100U + Parse2Digits(p + 2));

    hour = Parse2Digits(s_build_time);
    min  = Parse2Digits(s_build_time + 3);
    sec  = Parse2Digits(s_build_time + 6);

    days = DaysFromCivil((int32_t)year, month, day) - DAYS_1970_TO_2000;
    if (days < 0)
    {
        days = 0;
    }

    return (uint32_t)days * 86400UL + (uint32_t)hour * 3600UL +
           (uint32_t)min * 60UL + (uint32_t)sec;
}

void RTC_Init(void)
{
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_PWR | RCC_APB1Periph_BKP, ENABLE);
    PWR_BackupAccessCmd(ENABLE);

    if (BKP_ReadBackupRegister(BKP_DR1) != RTC_BKP_MAGIC)
    {
        /*
         * 首次运行本固件（或备用域掉过电）：
         * 直接复位备份域，把 RTC 时钟源设为 HSE/128（8MHz / 128 = 62500Hz）。
         * 主晶振此时一定在起振（CPU 就靠它经 PLL 得到 72MHz），无需等待 LSE/LSI，
         * 精度也由 8MHz 晶振保证；分频 62500 得到 1Hz 秒脉冲。
         */
        RCC_BackupResetCmd(ENABLE);
        RCC_BackupResetCmd(DISABLE);

        RCC_RTCCLKConfig(RCC_RTCCLKSource_HSE_Div128);
        RCC_RTCCLKCmd(ENABLE);
        RTC_WaitForSynchro();
        RTC_WaitForLastTask();

        RTC_SetPrescaler(62499U);           /* 62500Hz / 62500 = 1Hz */
        RTC_WaitForLastTask();

        RTC_SetCounter(BuildCompileTime());
        RTC_WaitForLastTask();

        BKP_WriteBackupRegister(BKP_DR1, RTC_BKP_MAGIC);
    }
    else
    {
        /* 备用域有电（复位/重启且 VDD 未断）：沿用原时间继续走 */
        RCC_RTCCLKCmd(ENABLE);
        RTC_WaitForSynchro();
    }
}

void RTC_GetDateTime(RTC_DateTime_TypeDef *dt)
{
    uint32_t counter = RTC_GetCounter();
    uint32_t days    = counter / 86400UL;
    uint32_t sod     = counter % 86400UL;
    int32_t  d1970   = (int32_t)days + DAYS_1970_TO_2000;
    int32_t  w;

    CivilFromDays(d1970, &dt->year, &dt->month, &dt->day);

    dt->hour = (uint8_t)(sod / 3600UL);
    dt->min  = (uint8_t)((sod % 3600UL) / 60UL);
    dt->sec  = (uint8_t)(sod % 60UL);

    w = (d1970 + 4) % 7;            /* 1970-01-01 是星期四 */
    if (w < 0)
    {
        w += 7;
    }
    dt->week = (uint8_t)w;
}
