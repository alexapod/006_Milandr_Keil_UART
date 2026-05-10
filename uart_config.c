#include "uart_config.h"

void UART2_Init_SPL(void) {
    PORT_InitTypeDef PORT_InitStruct;
    UART_InitTypeDef UART_InitStruct;

    RST_CLK_PCLKcmd(RST_CLK_PCLK_UART2 | RST_CLK_PCLK_PORTD, ENABLE);

    PORT_InitStruct.PORT_Pin = PORT_Pin_0 | PORT_Pin_1;
    PORT_InitStruct.PORT_OE = PORT_OE_IN;
    PORT_InitStruct.PORT_FUNC = PORT_FUNC_ALTER;
    PORT_InitStruct.PORT_MODE = PORT_MODE_DIGITAL;
    PORT_InitStruct.PORT_SPEED = PORT_SPEED_MAXFAST;
    PORT_InitStruct.PORT_PULL_UP = PORT_PULL_UP_ON;
    PORT_Init(MDR_PORTD, &PORT_InitStruct);

    

    UART_DeInit(MDR_UART2);

    UART_InitStruct.UART_BaudRate = 115200;
    UART_InitStruct.UART_WordLength = UART_WordLength8b;
    UART_InitStruct.UART_StopBits = UART_StopBits1;
    UART_InitStruct.UART_Parity = UART_Parity_No;
    UART_InitStruct.UART_HSOverSampling = UART_HSOverSampling_Disable;
    UART_Init(MDR_UART2, &UART_InitStruct);

    UART_Cmd(MDR_UART2, ENABLE);
    UART_ITConfig(MDR_UART2, UART_IT_RX, ENABLE);
    NVIC_EnableIRQ(UART2_IRQn);
}

void UART2_SendByte_SPL(uint8_t data) {
    while (UART_GetFlagStatus(MDR_UART2, UART_FLAG_TXFF) == SET);
    UART_SendData(MDR_UART2, data);
}

uint8_t UART2_ReceiveByte_SPL(void) {
    while (UART_GetFlagStatus(MDR_UART2, UART_FLAG_RXFE) == SET);
    return UART_ReceiveData(MDR_UART2);
}

void UART2_SendString_SPL(const char* str) {
    while (*str != '\0') {
        UART2_SendByte_SPL(*str);
        str++;
    }
}

uint32_t UART2_ReceiveString_SPL(char* buffer, uint32_t max_length) {
    uint32_t received = 0;

    while (received < max_length - 1) {
        char c = UART2_ReceiveByte_SPL();
        if (c == '\n' || c == '\r') break;
        buffer[received++] = c;
    }

    buffer[received] = '\0';
    return received;
}
