#ifndef UART_CONFIG_H
#define UART_CONFIG_H
#include "MDR32F9Q2I.h"                 // Device header
#include "MDR32FxQI_config.h"           // Device:Startup
#include "MDR32FxQI_port.h"             // Drivers:PORT
#include "MDR32FxQI_rst_clk.h"          // Drivers:RST_CLK
#include "MDR32FxQI_uart.h"             // Drivers:UART

void UART2_Init_SPL(void);
void UART2_SendByte_SPL(uint8_t data);
uint8_t UART2_ReceiveByte_SPL(void);
void UART2_SendString_SPL(const char* str);
uint32_t UART2_ReceiveString_SPL(char* buffer, uint32_t max_length);

#endif // UART_CONFIG_H
