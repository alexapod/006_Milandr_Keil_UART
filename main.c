#include "MDR32F9Q2I.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>  // Для strncmp()


// Битовые маски для регистра флагов UART (FR)
#define UART_FR_RXFE  (1U << 4)  // Receive FIFO Empty
#define UART_FR_TXFF  (1U << 5)  // Transmit FIFO Full
#define UART_FR_RXFF  (1U << 6)  // Receive FIFO Full
#define UART_FR_TXFE  (1U << 7)  // Transmit FIFO Empty

// Макроопределения
#define UART_RX           0
#define UART_TX           1
#define PORT_UART         MDR_UART2
#define PORT_UART_GPIO    MDR_PORTD
#define UART_IRQHandler   UART2_IRQHandler
#define UART_IRQn         UART2_IRQn

#define LED_PORT          MDR_PORTB
#define LED_1             3
#define LED_2             2
#define LED_3             1
#define LED_4             0

#define MY_UART MDR_UART2  // Замените на нужный UART (MDR_UART0, MDR_UART2 и т. д.)

volatile uint8_t led_blink_flag = 0;
volatile uint32_t systick_counter = 0;

volatile uint8_t uart_ready = 0;
volatile char uart_buffer[32];
volatile uint8_t buffer_index = 0;
volatile uint8_t counter_running = 0;
uint8_t count = 0;

// Прототип функции обработки команд
void show_menu(void);
void normalize_command(char* str);
void process_command(const char* cmd);




void SysTick_Init(void) {
    if (SysTick_Config(SystemCoreClock / 1000)) {
        while (1); // Ошибка настройки SysTick
    }
}

void SysTick_Handler(void) {
    systick_counter++;
}

void delay(uint32_t ms) {
    uint32_t start = systick_counter;
    while ((systick_counter - start) < ms);
}

void send_char(char c) {
    while (PORT_UART->FR & (1 << 5)); // Ждём готовности буфера
    PORT_UART->DR = c;
}

void send_string(const char* str) {
    for (int i = 0; str[i] != '\0'; i++) {
        send_char(str[i]);
    }
}

void send_number_ascii(uint8_t num) {
    char buffer[4];
    int index = 0;

    if (num == 0) {
        buffer[0] = '0';
        buffer[1] = '\0';
    } else {
        while (num > 0) {
            buffer[index++] = (num % 10) + '0';
            num /= 10;
        }
        buffer[index] = '\0';

        // Разворачиваем строку
        for (int i = 0; i < index / 2; i++) {
            char temp = buffer[i];
            buffer[i] = buffer[index - i - 1];
            buffer[index - i - 1] = temp;
        }
    }

    send_string(buffer);
}

static void init_GPIO(void) {
    // Разрешение тактирования порта B
    MDR_RST_CLK->PER_CLOCK |= (1 << 22);

    // Настройка светодиодов: выходы
    LED_PORT->OE |= ((1 << LED_1) | (1 << LED_2) |
                   (1 << LED_3) | (1 << LED_4));

    // Цифровой режим
    LED_PORT->ANALOG |= ((1 << LED_1) | (1 << LED_2) |
                     (1 << LED_3) | (1 << LED_4));

    // Низкая скорость
    LED_PORT->PWR |= ((3 << (LED_1 * 2)) | (3 << (LED_2 * 2)) |
                 (3 << (LED_3 * 2)) | (3 << (LED_4 * 2)));

    // Функция — GPIO
    LED_PORT->FUNC &= ~((3U << (LED_1 * 2)) | (3U << (LED_2 * 2)) |
                (3U << (LED_3 * 2)) | (3U << (LED_4 * 2)));

    // Инициализируем светодиоды в выключенном состоянии
    LED_PORT->RXTX &= ~((1 << LED_1) | (1 << LED_2) |
                  (1 << LED_3) | (1 << LED_4));
}

static void init_CPU(void) {
    // Включаем HSE
    MDR_RST_CLK->HS_CONTROL = 0x01;

    // Ждём стабилизации HSE (фиксированная задержка)
    delay(100);

    // Настройка тактирования: HSE → CPU_C1 → HCLK
    MDR_RST_CLK->CPU_CLOCK = (2 << 0) | (1 << 8);
}

static void init_UART(void) {
    // Разрешение тактирования UART2 и порта D
    MDR_RST_CLK->PER_CLOCK |= (1 << 7) | (1 << 24);

    // Настройка пинов PD0 (RX) и PD1 (TX)
    PORT_UART_GPIO->FUNC |= (2 << (UART_RX * 2)); // Альтернативная функция
    PORT_UART_GPIO->ANALOG |= (1 << UART_RX);     // Цифровой режим
    PORT_UART_GPIO->FUNC |= (2 << (UART_TX * 2));
    PORT_UART_GPIO->ANALOG |= (1 << UART_TX);
    PORT_UART_GPIO->PWR |= (3 << (UART_TX * 2));  // Высокая скорость

    // Тактирование UART
    MDR_RST_CLK->UART_CLOCK = (0 << 8u) | (1 << 25u);

    // Параметры UART: 115200, 8N1
    PORT_UART->IBRD = 4;   // Integer Baud Rate Divisor
    PORT_UART->FBRD = 22; // Fractional Baud Rate Divisor
    PORT_UART->LCR_H = (3 << 5); // 8 бит, 1 стоп‑бит, без чётности

    // Включение UART, передатчика и приёмника
    PORT_UART->CR = (1 << 0) | (1 << 8) | (1 << 9);

    // Разрешаем прерывание по приёму
    PORT_UART->IMSC |= (1 << 4);

    // Включаем прерывание UART2 в NVIC
    NVIC_EnableIRQ(UART_IRQn);
}
void UART_IRQHandler(void) {
    uint8_t data;

    if (MY_UART->FR & UART_FR_RXFE) return; // Буфер пуст
    data = (uint8_t)(MY_UART->DR & 0xFF);

    if (data == '\r' || data == '\n') {
        if (buffer_index > 0) {
            uart_buffer[buffer_index] = '\0';

            // Первое подключение — показываем приветствие и меню
            if (!uart_ready) {
                uart_ready = 1;
                send_string("\r\nTerminal connected!\r\n");
                show_menu(); // Вызываем меню при первом подключении
            } else {
                // Последующие команды — обрабатываем
                process_command((const char*)uart_buffer);
                send_string("> "); // Приглашение для следующей команды
            }

            buffer_index = 0; // Очищаем буфер
        } else {
            // Пустая строка — просто показываем приглашение
            if (uart_ready) {
                send_string("> ");
            } else {
                uart_ready = 1;
                send_string("\r\nTerminal connected!\r\n");
                show_menu();
            }
        }
    } else if (buffer_index < 31) {
        uart_buffer[buffer_index++] = data;
    }
}




void show_menu(void) {
    send_string("\r\n");
    send_string("================================\r\n");
    send_string("       MICROCONTROLLER MENU\r\n");
    send_string("================================\r\n");
    send_string("1. LED1 ON/OFF  - Control LED 1\r\n");
    send_string("2. LED2 ON/OFF  - Control LED 2\r\n");
    send_string("3. LED3 ON/OFF  - Control LED 3\r\n");
    send_string("4. LED4 ON/OFF  - Control LED 4\r\n");
    send_string("5. ALL ON/OFF   - Turn all LEDs on/off\r\n");
    send_string("6. STATUS       - Show LED status\r\n");
    send_string("7. START COUNT  - Start counter\r\n");
    send_string("8. STOP COUNT   - Stop counter\r\n");
    send_string("9. HELP         - Show this menu\r\n");
    send_string("0. EXIT         - Exit menu\r\n");
    send_string("================================\r\n");
    send_string("> ");
}

void normalize_command(char* str) {
    // Удаляем символы конца строки и пробелы в конце
    int len = strlen(str);
    while (len > 0 && (str[len - 1] == '\r' || str[len - 1] == '\n' || str[len - 1] == ' ')) {
        str[--len] = '\0';
    }

    // Удаляем пробелы в начале строки
    int start = 0;
    while (str[start] == ' ') {
        start++;
    }
    if (start > 0) {
        memmove(str, str + start, len - start + 1);
    }

    // Приводим к верхнему регистру
    for (int i = 0; str[i]; i++) {
        if (str[i] >= 'a' && str[i] <= 'z') {
            str[i] = str[i] - 'a' + 'A';
        }
    }
}


void process_command(const char* cmd) {
    char local_cmd[32];
    strncpy(local_cmd, cmd, 31);
    local_cmd[31] = '\0';

    normalize_command(local_cmd);

    if (strcmp(local_cmd, "LED1 ON") == 0) {
        LED_PORT->RXTX |= (1 << LED_1);
        send_string("LED1: ON\r\n");
    } else if (strcmp(local_cmd, "LED1 OFF") == 0) {
        LED_PORT->RXTX &= ~(1 << LED_1);
        send_string("LED1: OFF\r\n");
    } else if (strcmp(local_cmd, "LED2 ON") == 0) {
        LED_PORT->RXTX |= (1 << LED_2);
        send_string("LED2: ON\r\n");
    } else if (strcmp(local_cmd, "LED2 OFF") == 0) {
        LED_PORT->RXTX &= ~(1 << LED_2);
        send_string("LED2: OFF\r\n");
    } else if (strcmp(local_cmd, "LED3 ON") == 0) {
        LED_PORT->RXTX |= (1 << LED_3);
        send_string("LED3: ON\r\n");
    } else if (strcmp(local_cmd, "LED3 OFF") == 0) {
        LED_PORT->RXTX &= ~(1 << LED_3);
        send_string("LED3: OFF\r\n");
    } else if (strcmp(local_cmd, "LED4 ON") == 0) {
        LED_PORT->RXTX |= (1 << LED_4);
        send_string("LED4: ON\r\n");
    } else if (strcmp(local_cmd, "LED4 OFF") == 0) {
        LED_PORT->RXTX &= ~(1 << LED_4);
        send_string("LED4: OFF\r\n");
    } else if (strcmp(local_cmd, "ALL ON") == 0) {
        LED_PORT->RXTX |= ((1 << LED_1) | (1 << LED_2) |
                  (1 << LED_3) | (1 << LED_4));
        send_string("All LEDs: ON\r\n");
    } else if (strcmp(local_cmd, "ALL OFF") == 0) {
        LED_PORT->RXTX &= ~((1 << LED_1) | (1 << LED_2) |
                 (1 << LED_3) | (1 << LED_4));
        send_string("All LEDs: OFF\r\n");
    } else if (strcmp(local_cmd, "STATUS") == 0) {
        send_string("Current status:\r\n");
        send_string("  LED1: ");
        send_string((LED_PORT->RXTX & (1 << LED_1)) ? "ON" : "OFF");
        send_string("\r\n");
        send_string("  LED2: ");
        send_string((LED_PORT->RXTX & (1 << LED_2)) ? "ON" : "OFF");
        send_string("\r\n");
        send_string("  LED3: ");
        send_string((LED_PORT->RXTX & (1 << LED_3)) ? "ON" : "OFF");
        send_string("\r\n");
        send_string("  LED4: ");
        send_string((LED_PORT->RXTX & (1 << LED_4)) ? "ON" : "OFF");
        send_string("\r\n");
    } else if (strcmp(local_cmd, "START COUNT") == 0) {
        counter_running = 1;
        count = 0; // Сброс счётчика
        send_string("Counter started!\r\n");
    } else if (strcmp(local_cmd, "STOP COUNT") == 0) {
        counter_running = 0;
        send_string("Counter stopped!\r\n");
    } else if (strcmp(local_cmd, "HELP") == 0 || strcmp(local_cmd, "9") == 0) {
        show_menu();
    } else if (strcmp(local_cmd, "EXIT") == 0 || strcmp(local_cmd, "0") == 0) {
        send_string("Exiting menu. Type 'HELP' to show menu again.\r\n> ");
    } else {
        send_string("Unknown command. Type 'HELP' for available commands.\r\n> ");
    }
}





int main(void) {
    SysTick_Init();
    init_CPU();
    delay(50);

    init_GPIO();
    init_UART();

    delay(100); // Задержка для стабилизации UART

    send_string("System started. Waiting for terminal connection...\r\n");

    while (1) {
        static uint32_t led1_timer = 0, led2_timer = 0, led3_timer = 0, led4_timer = 0;
        static uint32_t counter_timer = 0;

        // Управление миганием светодиодов (работает всегда)
        if ((systick_counter - led1_timer) >= 500) {
            LED_PORT->RXTX ^= (1 << LED_1);
            led1_timer = systick_counter;
        }
        if ((systick_counter - led2_timer) >= 750) {
            LED_PORT->RXTX ^= (1 << LED_2);
            led2_timer = systick_counter;
        }
        if ((systick_counter - led3_timer) >= 1000) {
            LED_PORT->RXTX ^= (1 << LED_3);
            led3_timer = systick_counter;
        }
        if ((systick_counter - led4_timer) >= 1250) {
            LED_PORT->RXTX ^= (1 << LED_4);
            led4_timer = systick_counter;
        }

        // Условный вывод счётчика — только если он запущен
        if (counter_running) {
            if ((systick_counter - counter_timer) >= 1000) { // Раз в секунду
                send_string("Count: ");
                send_number_ascii(count);
                send_string("\r\n");
                counter_timer = systick_counter;
                count++;
            }
        }

        // Обработка мигания светодиода по приёму данных (из прерывания)
        if (led_blink_flag) {
            LED_PORT->RXTX ^= (1 << LED_2);
            delay(50);
            LED_PORT->RXTX ^= (1 << LED_2);
            led_blink_flag = 0;
        }

        delay(1); // Минимальная задержка для стабильности цикла
    }
}