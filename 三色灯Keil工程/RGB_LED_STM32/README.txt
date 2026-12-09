野火指南者（STM32F103VET6）三色灯（RGB LED）Keil 工程
=====================================================

一、硬件（依据《野火_指南者原理图》LED 部分）
  三色灯型号 RGBLED_5MM，共阳极接 3V3，低电平点亮：
    红 R —— PB5（限流电阻 470R，TIM3_CH2）
    绿 G —— PB0（限流电阻 330R，TIM3_CH3）
    蓝 B —— PB1（限流电阻 100R，TIM3_CH4）

二、现象
  红、绿、蓝、黄（红+绿）、紫（红+蓝）、青（绿+蓝）、白（三色全亮）
  依次点亮，每种颜色 1 秒；一轮结束后全部熄灭 1 秒，循环往复。

三、文件说明
  User\main.c      主程序：SysTick 毫秒延时 + 颜色轮播
  User\bsp_led.c   三色灯驱动：GPIO 初始化、按颜色掩码点灯
  User\bsp_led.h   引脚与颜色宏定义
  Project\RGB_LED.uvprojx  Keil 工程（标准库，已配置 STM32F10x 器件与 hex 输出）

四、使用方法
  1. 打开 Project\RGB_LED.uvprojx；
  2. Build（F7）——本工程已实测 0 Error / 0 Warning；
  3. 下载：接好仿真器后点 Load（F8）；或把 Output\RGB_LED.hex
     用 mcuisp / FlyMcu 通过 USB 串口 ISP 下载（BOOT0=0，波特率 115200）。

五、只想要单色常亮
  把 main.c 的 while(1) 内改成：
      LED_SetColor(LED_COLOR_RED);   /* 红；绿=GREEN，蓝=BLUE，白=WHITE */
      while (1) { }
  三色灯就会一直亮这一种颜色。

六、如果灯不亮 / 亮的规律相反
  本板为共阳极（低电平点亮），代码按此编写。
  若实测是高电平点亮，把 bsp_led.c 里 LED_SetColor 结尾两行对调即可：
      LED_PORT->BRR  = (uint16_t)off_bits;   /* 灭 */
      LED_PORT->BSRR = (uint16_t)on_bits;    /* 亮 */
