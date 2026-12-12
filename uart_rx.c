/* uart_rx.c ===================================================================

This module handles UART configuration and provides a queue/ring-buffer for
storing received bytes, as well as a timeout mechanism.

As an implementation detail, it should be explained that the buffer size is
required to be a power of two, since this has several advantages.

The alternative is generally to store indices such that they will be valid for
directly accessing elements of the buffer array at any time. For an arbitrary
buffer size, this usually involves wrapping around index values using the modulo
operator after every single operation.

Use of the modulo operator can be expensive; examining disassembled code reveals
that in the ARM architecture used on this chip it resolves to a call of the
built-in function __aeabi_idivmod. When the operand is a power of two, however,
this can be replaced with an efficient bit-mask operation.

Furthermore, this approach allows for index wrapping to be only done when
accessing elements in the buffer, rather than every time an index is stored or
manipulated. This is due to the fact that unsigned overflow is reliably defined,
essentially providing "free" power-of-two wrap around behavior.

This also provides easy differentiation of queue empty and full states. No
additional flags are required, and every element of the buffer can be used.
This is also utilized when determining validity of the timeout index.

Note that all index values visible externally (and passed into the functions
below) are indices into the abstract queue, rather than the underlying buffer.
That is, they are offsets relative to the queue start index.

============================================================================= */
#include "uart_rx.h"

/* === LIBRARY HEADERS === */

#include <stddef.h>
#include <stdbool.h>
#include STDIO_H
#include "fsl_lptmr.h"
#include "fsl_lpuart.h"

/* === PROJECT HEADERS === */

#include "parser.h"

/* === PREPROCESSOR & TYPE DEFINITIONS === */

#define UART_RX_IRQ				LPUART0_IRQn
#define UART_RX_HANDLER			LPUART0_IRQHandler

#define UART_BAUD_RATE			2400u
#define LPUART0SRC_IRC48M		0x01			// See documentation for SIM_SOPT2 register.
#define UART_CLOCK				kCLOCK_McgIrc48MClk

#define UART_TIMER				LPTMR0
#define UART_TIMEOUT_IRQ		LPTMR0_IRQn
#define UART_TIMEOUT_HANDLER	LPTMR0_IRQHandler

#define TIMER_CLOCK				kCLOCK_LpoClk	// As per default configuration.
#define RESPONSE_TIMEOUT_MSEC	100u
#define RESPONSE_TIMEOUT_TICKS	MSEC_TO_COUNT(RESPONSE_TIMEOUT_MSEC, CLOCK_GetFreq(TIMER_CLOCK))

#define RX_BUFFER_SIZE 			512u
#define RX_BUFFER_INDEX_MASK	( RX_BUFFER_SIZE - 1 )

/* === VARIABLE DECLARATIONS & DEFINITIONS === */

static volatile unsigned char rxBuffer[RX_BUFFER_SIZE];
	// NOTE: Index values must be masked with RX_BUFFER_INDEX_MASK when accessing this array.

static volatile size_t queueStart = 0;			// Location of the first byte in the queue.
static volatile size_t queueEnd = 0;			// Location to store new bytes.

static volatile size_t timeoutIndex = -1;		// Location at which the last timeout occurred.

/* === FUNCTION DECLARATIONS & PROTOTYPES === */

static void UART_InitializeTimer(unsigned priorityLevel);
static bool UART_AddByteToQueue(unsigned char byte);
static void UART_SaveTimeout(void);
static void UART_ResetTimeout(void);

/* === FUNCTION DEFINITIONS === */

/* =============================================================================
Purpose	: Initialize UART peripheral, clocks, and interrupt.
Inputs	: priorityLevel - NVIC priority level to run the UART interrupt at.
		 	  Suggest a high priority to prevent data register overruns.
Note	: Also configures the timer peripheral using the same priority level.
============================================================================= */
void UART_Initialize(unsigned priorityLevel)
{
	_Static_assert( 0 == ( RX_BUFFER_SIZE & (RX_BUFFER_SIZE - 1) ),
			"Buffer size must be a power of two." );

	const lpuart_config_t uartConfig = {
			.baudRate_Bps	= UART_BAUD_RATE,
			.parityMode		= kLPUART_ParityDisabled,
			.dataBitsCount	= kLPUART_EightDataBits,
			.isMsb			= false,
			.stopBitCount	= kLPUART_OneStopBit,
			.enableTx		= true,
			.enableRx		= true
		};

	CLOCK_SetLpuart0Clock(LPUART0SRC_IRC48M);
	LPUART_Init(UART_PERIPHERAL, &uartConfig, CLOCK_GetFreq(UART_CLOCK));

	NVIC_SetPriority(UART_RX_IRQ, priorityLevel);
	LPUART_EnableInterrupts(UART_PERIPHERAL,	// Interrupt whenever a byte is received.
			kLPUART_RxDataRegFullInterruptEnable | kLPUART_RxOverrunInterruptEnable);

	UART_InitializeTimer(priorityLevel); 		// Configure timeout mechanism.
	EnableIRQ(UART_RX_IRQ);
}

/* =============================================================================
Purpose	: Initialize the timer peripheral to handle receive timeouts.
Inputs	: priorityLevel - NVIC priority level for timer interrupts.
Notes	: The same priority as the UART interrupt should be used to prevent
		  nesting/race conditions since they access the same resources.
============================================================================= */
static void UART_InitializeTimer(unsigned priorityLevel)
{
	lptmr_config_t timerConfig = { 0 };

	LPTMR_GetDefaultConfig(&timerConfig);
	LPTMR_Init(UART_TIMER, &timerConfig);

	NVIC_SetPriority(UART_TIMEOUT_IRQ, priorityLevel);
	LPTMR_EnableInterrupts(UART_TIMER, kLPTMR_TimerInterruptEnable);
	EnableIRQ(UART_TIMEOUT_IRQ);

	LPTMR_SetTimerPeriod(UART_TIMER, RESPONSE_TIMEOUT_TICKS);
	LPTMR_StartTimer(UART_TIMER);
}

/* =============================================================================
Purpose	: Define UART receive handler to read incoming bytes.
Notes	: Bytes flagged with noise/framing errors are discarded. This function
		  also resets the timer peripheral and signals to the parser that new
		  data is pending.
============================================================================= */
void UART_RX_HANDLER(void)
{
	uint32_t uartStatus = LPUART_GetStatusFlags(UART_PERIPHERAL);
	bool errorOccurred = uartStatus
			& ( kLPUART_NoiseErrorFlag | kLPUART_FramingErrorFlag );

	if ( uartStatus & kLPUART_RxDataRegFullFlag )
	{		// Reading from data register clears the RX register full flag.
		unsigned char rxByte = LPUART_ReadByte(UART_PERIPHERAL);

		if ( !errorOccurred && UART_AddByteToQueue(rxByte) )
		{
			PARSER_SetBytesPending();
			UART_ResetTimeout();
		}
	}

//	if ( uartStatus & kLPUART_RxOverrunFlag ) 	 puts("WARNING: Data register overrun.");
//	if ( uartStatus & kLPUART_NoiseErrorFlag ) 	 puts("WARNING: Noise error.");
//	if ( uartStatus & kLPUART_FramingErrorFlag ) puts("WARNING: Framing error.");

	LPUART_ClearStatusFlags(UART_PERIPHERAL,
			kLPUART_RxOverrunFlag | kLPUART_NoiseErrorFlag | kLPUART_FramingErrorFlag);
}

/* =============================================================================
Purpose	: Implement timer interrupt handler for UART receive timeout.
Notes	: Timer is stopped to prevent timeout from recurring. Should be
		  restarted once a new byte is received.
============================================================================= */
void UART_TIMEOUT_HANDLER(void)
{
	UART_SaveTimeout();
	LPTMR_StopTimer(UART_TIMER);
}

/* =============================================================================
Purpose	: Helper functions to determine information about the UART byte queue.
Returns : Information about the state of the UART queue.
============================================================================= */
size_t 	UART_GetQueueLength(void) 	{ return queueEnd - queueStart; }
bool 	UART_QueueEmpty(void) 		{ return queueStart == queueEnd; }
bool 	UART_QueueFull(void) 		{ return RX_BUFFER_SIZE <= UART_GetQueueLength(); }

/* =============================================================================
Purpose	: Provide a method for adding new bytes to the UART queue.
Inputs	: byte - The byte to be inserted into the queue.
Returns	: [true] if the byte was successfully added. This can fail if the queue
		  is already full.
Notes	: Bytes are added to the end of the UART queue. Any and all modification
		  of the queue buffer and end index parameter should be done via this
		  function.
============================================================================= */
static bool UART_AddByteToQueue(unsigned char byte)
{
	if ( !UART_QueueFull() )
	{
		size_t bufferIndex = queueEnd & RX_BUFFER_INDEX_MASK;

		rxBuffer[bufferIndex] = byte;
		++queueEnd;

		return true;
	}
	else
	{
		puts("WARNING: Queue full, discarding byte.");
		return false;
	}
}

/* =============================================================================
Purpose	: Provide a method for other modules to read bytes received from the
		  UART peripheral.
Inputs	: offset - Index into the abstract queue. Byte will be read from this
		      location.
Returns	: The byte located at the provided position in the queue.
Notes	: Queue bounds are not enforced when calling this function. Length of
		  the queue should be validated before reading from a given index.
============================================================================= */
unsigned char UART_ReadQueuedByte(size_t offset)
{
	size_t bufferIndex = (queueStart + offset) & RX_BUFFER_INDEX_MASK;

	if ( offset >= UART_GetQueueLength() )
	{
		puts("ERROR: Attempting to read byte outside of queue.");
	}

	return rxBuffer[bufferIndex];
}

/* =============================================================================
Purpose	: Free up space in the UART data queue.
Inputs	: byteCount - Number of bytes to remove from the queue.
Notes	: Bytes are removed from the start of the queue. This is done by moving
		  up the start index; though the data is still there, this allows it to
		  be overwritten later on when necessary.
Returns : The number of bytes removed from the UART queue.
============================================================================= */
size_t UART_AdvanceQueue(size_t byteCount)
{
	size_t queueLength = UART_GetQueueLength();

	if ( byteCount > queueLength )
	{
		printf("WARNING: Attempted to advance queue %u byte(s) "
			"when queue contained only %u element(s).\n", byteCount, queueLength);
		byteCount = queueLength;
	}

	queueStart += byteCount;
	return byteCount;
}

/* =============================================================================
Purpose	: Record that a timeout occurred.
Notes	: Stores the current queue end index to indicate that a timeout occurred
		  while waiting for that byte. Only one timeout index can be retained at
		  a time, but this is sufficient as previous bytes will have finished
		  being processed by the time the next timeout occurs.
============================================================================= */
static void UART_SaveTimeout(void)
{
	size_t offset = timeoutIndex - queueStart;

	if ( offset < UART_GetQueueLength() )
	{
		puts("WARNING: Overwriting previous timeout.");
	}

	timeoutIndex = queueEnd;
}

/* =============================================================================
Purpose	: Check if a timeout occurred.
Inputs	: offset - Index into the queue.
Returns : [true] if a timeout occurred while waiting for the byte at the
		  given offset. [false], otherwise.
============================================================================= */
bool UART_TimeoutOccurred(size_t offset)
{
	size_t queueIndex = queueStart + offset;

	if ( offset > UART_GetQueueLength() )
	{
		puts("ERROR: Attempting to read timeout index outside of queue.");
	}

	return timeoutIndex == queueIndex;
}

/* =============================================================================
Purpose	: Revert timeout parameters to their initial state.
Notes	: Intended to be called whenever a new byte is received.
============================================================================= */
static void UART_ResetTimeout(void)
{
	LPTMR_StopTimer(UART_TIMER);
	NVIC_ClearPendingIRQ(UART_TIMEOUT_IRQ);

	if ( timeoutIndex == (size_t)( queueEnd + 1u ) )
	{	// Move invalid timeout index out of the way.
		timeoutIndex = queueStart - 1u;
	}

	LPTMR_StartTimer(UART_TIMER);
}
