/**********************************************************************
 *  字符型液晶 LCD1602 + 串口(UART) 字符接收显示程序
 *  --------------------------------------------------------------------
 *  芯片 : STC89C52 / AT89C52 / AT89S52（Keil C51 直接编译）
 *  晶振 : 11.0592 MHz
 *  功能 : 上位机串口发来的可打印字符，按行显示在 1602 上
 *         收到 '\n' 换行；一行满 16 字符自动换行；
 *         超过两行时整屏上滚；收到的字符可原样回传上位机
 *  --------------------------------------------------------------------
 *  接线（8 位数据总线）：
 *   LCD1602  VSS --> GND        VDD --> +5V
 *            V0  --> 10k 电位器中间脚（调对比度，必接，否则可能全黑/全白）
 *            RS  --> P2.6      RW  --> P2.5      E --> P2.7
 *            D0~D7 --> P0.0~P0.7（P0 口内部无上拉，必须外接 10k 排阻）
 *            A(15) --> +5V 串 100Ω   K(16) --> GND（背光限流）
 *  --------------------------------------------------------------------
 *  串口参数：9600bps，8 数据位，无校验，1 停止位，无流控
 *  波特率（11.0592MHz）与 TH1 对照：
 *      4800  : TH1 = 0xFA , SMOD = 0
 *      9600  : TH1 = 0xFD , SMOD = 0     <-- 本程序使用（无误差）
 *      19200 : TH1 = 0xFD , SMOD = 1     PCON |= 0x80
 *      57600 : TH1 = 0xFF , SMOD = 1     PCON |= 0x80
 *      （11.0592MHz 出不了 115200，需换 22.1184MHz 晶振）
 *  --------------------------------------------------------------------
 *  测试方法：串口助手选 COM 口、9600 8N1，勾选"发送新行"，
 *            发 "Hello" 再发 "World" -> 第一行 Hello，第二行 World
 *  注意：只显示 ASCII 0x20~0x7E；发中文（GBK 双字节）会被忽略，
 *        1602 的 CGROM 无汉字，要显示汉字需做 CGRAM 取模。
 **********************************************************************/

#include <reg52.h>
#include <intrins.h>

/* ================= 引脚定义：按自己板子改这里 ================= */
#define LCD_DATA   P0          /* 数据线 D0~D7 */
sbit LCD_RS = P2^6;
sbit LCD_RW = P2^5;
sbit LCD_E  = P2^7;

/* ================= 编译开关 ================= */
#define ECHO      1            /* 1=收到的字符回传上位机；0=不回传 */
#define RB_SIZE   64           /* 串口接收环形缓冲，必须为 2 的幂 */

/* ================= 显示影子缓存 =================
 * scr 保存两行实际内容，滚动时靠它重绘，比读 1602 RAM 简单可靠
 */
static unsigned char scr[2][16];
static unsigned char row = 0, col = 0;

/* ================= 串口接收环形缓冲 ================= */
static unsigned char rb[RB_SIZE];
static volatile unsigned char rb_head = 0, rb_tail = 0;

/* ================= 延时 ================= */
void delay_ms(unsigned int ms)
{
    unsigned int i, j;
    for (i = ms; i > 0; i--)
        for (j = 110; j > 0; j--) ;
}

/* ================= LCD1602 底层驱动 ================= */
void lcd_busy(void)
{
    unsigned char t;
    LCD_DATA = 0xFF;               /* 读之前先写 1，P0 才能被外部拉低 */
    LCD_RS = 0;
    LCD_RW = 1;
    do {
        LCD_E = 1;
        _nop_();
        t = LCD_DATA;              /* 读忙标志 BF(D7) 与地址 */
        LCD_E = 0;
    } while (t & 0x80);
}

void lcd_write_cmd(unsigned char cmd)
{
    lcd_busy();
    LCD_RS = 0;
    LCD_RW = 0;
    LCD_DATA = cmd;
    LCD_E = 1;
    _nop_(); _nop_();
    LCD_E = 0;
}

void lcd_write_data(unsigned char dat)
{
    lcd_busy();
    LCD_RS = 1;
    LCD_RW = 0;
    LCD_DATA = dat;
    LCD_E = 1;
    _nop_(); _nop_();
    LCD_E = 0;
}

/* 光标定位：r=0/1 行，c=0~15 列 */
void lcd_goto(unsigned char r, unsigned char c)
{
    unsigned char addr;
    addr = (r == 0) ? c : (unsigned char)(0x40 + c);
    lcd_write_cmd((unsigned char)(0x80 | addr));
}

/* 上电初始化，标准 4 步流程 */
void lcd_init(void)
{
    delay_ms(15);                  /* 上电需 >15ms 才稳定 */
    lcd_write_cmd(0x38);           /* 8 位总线、2 行、5x8 点阵 */
    delay_ms(5);
    lcd_write_cmd(0x38);           /* 重复三次，保证可靠同步 */
    delay_ms(1);
    lcd_write_cmd(0x38);
    lcd_write_cmd(0x0C);           /* 开显示、无光标、不闪烁 */
    lcd_write_cmd(0x06);           /* 写一个字符后地址自动 +1 */
    lcd_write_cmd(0x01);           /* 清屏 */
    delay_ms(2);
}

void lcd_puts(unsigned char r, unsigned char c, const char *s)
{
    lcd_goto(r, c);
    while (*s)
        lcd_write_data((unsigned char)(*s++));
}

/* ================= 显示逻辑 ================= */
void lcd_redraw_row(unsigned char r)
{
    unsigned char i;
    lcd_goto(r, 0);
    for (i = 0; i < 16; i++)
        lcd_write_data(scr[r][i]);
}

/* 整屏上滚一行：第 2 行搬到第 1 行，第 2 行清空 */
void lcd_scroll_up(void)
{
    unsigned char i, r;
    for (i = 0; i < 16; i++)
        scr[0][i] = scr[1][i];
    for (i = 0; i < 16; i++)
        scr[1][i] = ' ';
    for (r = 0; r < 2; r++)
        lcd_redraw_row(r);
    row = 1;
    col = 0;
}

void lcd_newline(void)
{
    if (row == 0) {
        row = 1;
        col = 0;
    } else {
        lcd_scroll_up();
    }
}

/* 送入一个字符：自动换行 / 忽略不可显示字符 */
void lcd_put_char(unsigned char ch)
{
    if (ch == '\r') return;                       /* 吃掉回车 */
    if (ch == '\n') { lcd_newline(); return; }    /* 换行 */
    if (ch < 0x20 || ch > 0x7E) return;           /* 只显示可打印 ASCII */
    if (col >= 16) lcd_newline();                 /* 满 16 字符自动另起一行 */
    scr[row][col] = ch;
    lcd_goto(row, col);
    lcd_write_data(ch);
    col++;
}

/* ================= 串口 ================= */
void uart_init(void)
{
    SCON = 0x50;                   /* 方式 1：10 位异步收发，允许接收 */
    TMOD &= 0x0F;
    TMOD |= 0x20;                  /* 定时器 1 方式 2：8 位自动重装 */
    TH1 = 0xFD;                    /* 9600bps @ 11.0592MHz, SMOD=0 */
    TL1 = 0xFD;
    TR1 = 1;
    ES = 1;                        /* 开串口中断 */
    EA = 1;                        /* 开总中断 */
}

void uart_send(unsigned char c)
{
    TI = 0;
    SBUF = c;
    while (!TI) ;                  /* 等发送完成 */
    TI = 0;
}

/* 接收中断：只做入环形缓冲，耗时操作放主循环，避免丢字节 */
void uart_isr(void) interrupt 4
{
    if (RI) {
        RI = 0;
        rb[rb_head] = SBUF;
        rb_head = (unsigned char)((rb_head + 1) & (RB_SIZE - 1));
    }
    /* TI 引起的进中断什么都不做，由 uart_send 轮询处理 */
}

/* ================= 主函数 ================= */
void main(void)
{
    unsigned char ch, i, r;

    for (r = 0; r < 2; r++)
        for (i = 0; i < 16; i++)
            scr[r][i] = ' ';

    lcd_init();
    lcd_puts(0, 0, "UART -> LCD1602");     /* 开机提示 */
    lcd_puts(1, 0, "9600 8N1 Ready");

    uart_init();
    delay_ms(1000);

    lcd_write_cmd(0x01);                   /* 清掉开机提示，进入接收 */
    delay_ms(2);

    while (1) {
        if (rb_tail != rb_head) {          /* 缓冲区里有新字节 */
            ch = rb[rb_tail];
            rb_tail = (unsigned char)((rb_tail + 1) & (RB_SIZE - 1));
#if ECHO
            uart_send(ch);                 /* 回显给上位机 */
#endif
            lcd_put_char(ch);
        }
    }
}