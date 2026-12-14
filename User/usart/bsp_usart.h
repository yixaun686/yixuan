#ifndef __BSP_USART_H
#define __BSP_USART_H

#include "stm32f10x.h"
#include <stdio.h>

/* 指南者：CH340 转串口接 PA9(TX) / PA10(RX) */
#define USART_PORT        USART1
#define USART_GPIO_PORT   GPIOA
#define USART_TX_PIN      GPIO_Pin_9
#define USART_RX_PIN      GPIO_Pin_10
#define USART_BAUDRATE    115200

void USART_Config(void);
void USART_SendByte(uint8_t byte);
void USART_SendString(char *str);
uint8_t USART_GetByte(uint8_t *byte);

#endif /* __BSP_USART_H */
