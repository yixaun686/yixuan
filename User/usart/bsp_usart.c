#include "bsp_usart.h"

#define RX_BUFFER_SIZE 256

static volatile uint8_t  s_rx_buffer[RX_BUFFER_SIZE];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;

/*
 * USART1 初始化：115200 8N1，PA9 复用推挽输出，PA10 浮空输入
 * 打开接收非空中断，中断里把收到的字节放进环形缓冲
 */
void USART_Config(void)
{
    GPIO_InitTypeDef  GPIO_InitStructure;
    USART_InitTypeDef USART_InitStructure;
    NVIC_InitTypeDef  NVIC_InitStructure;

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_USART1, ENABLE);

    GPIO_InitStructure.GPIO_Pin   = USART_TX_PIN;
    GPIO_InitStructure.GPIO_Mode  = GPIO_Mode_AF_PP;
    GPIO_InitStructure.GPIO_Speed = GPIO_Speed_50MHz;
    GPIO_Init(USART_GPIO_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.GPIO_Pin  = USART_RX_PIN;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_IN_FLOATING;
    GPIO_Init(USART_GPIO_PORT, &GPIO_InitStructure);

    USART_InitStructure.USART_BaudRate            = USART_BAUDRATE;
    USART_InitStructure.USART_WordLength          = USART_WordLength_8b;
    USART_InitStructure.USART_StopBits            = USART_StopBits_1;
    USART_InitStructure.USART_Parity              = USART_Parity_No;
    USART_InitStructure.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
    USART_InitStructure.USART_Mode                = USART_Mode_Rx | USART_Mode_Tx;
    USART_Init(USART_PORT, &USART_InitStructure);

    USART_ITConfig(USART_PORT, USART_IT_RXNE, ENABLE);

    NVIC_InitStructure.NVIC_IRQChannel                   = USART1_IRQn;
    NVIC_InitStructure.NVIC_IRQChannelPreemptionPriority = 1;
    NVIC_InitStructure.NVIC_IRQChannelSubPriority        = 1;
    NVIC_InitStructure.NVIC_IRQChannelCmd                = ENABLE;
    NVIC_Init(&NVIC_InitStructure);

    USART_Cmd(USART_PORT, ENABLE);
}

void USART_SendByte(uint8_t byte)
{
    USART_SendData(USART_PORT, byte);
    while (USART_GetFlagStatus(USART_PORT, USART_FLAG_TXE) == RESET);
}

void USART_SendString(char *str)
{
    while (*str != '\0')
    {
        USART_SendByte((uint8_t)*str);
        str++;
    }
}

/* 非阻塞取一个字节，返回 1 表示取到了，0 表示缓冲是空的 */
uint8_t USART_GetByte(uint8_t *byte)
{
    if (s_rx_head == s_rx_tail)
    {
        return 0;
    }

    *byte = s_rx_buffer[s_rx_tail];
    s_rx_tail = (uint16_t)((s_rx_tail + 1) % RX_BUFFER_SIZE);
    return 1;
}

void USART1_IRQHandler(void)
{
    uint8_t  data;
    uint16_t next;

    if (USART_GetITStatus(USART_PORT, USART_IT_RXNE) != RESET)
    {
        data = (uint8_t)USART_ReceiveData(USART_PORT);

        next = (uint16_t)((s_rx_head + 1) % RX_BUFFER_SIZE);
        if (next != s_rx_tail)
        {
            s_rx_buffer[s_rx_head] = data;
            s_rx_head = next;
        }

        USART_ClearITPendingBit(USART_PORT, USART_IT_RXNE);
    }
}

/* printf 重定向到 USART1（工程已勾选 MicroLIB） */
int fputc(int ch, FILE *f)
{
    (void)f;
    USART_SendByte((uint8_t)ch);
    return ch;
}
