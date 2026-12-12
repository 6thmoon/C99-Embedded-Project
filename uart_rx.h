#ifndef UART_RX_H_
#define UART_RX_H_

#include <stddef.h>
#include <stdbool.h>
#include "MKL03Z4.h"

#define UART_PERIPHERAL LPUART0

void UART_Initialize(unsigned priorityLevel);

size_t UART_GetQueueLength(void);
bool UART_QueueEmpty(void);
bool UART_QueueFull(void);

unsigned char UART_ReadQueuedByte(size_t index);
size_t UART_AdvanceQueue(size_t byteCount);
bool UART_TimeoutOccurred(size_t index);

#endif /* #ifndef UART_RX_H_ */
