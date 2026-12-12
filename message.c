/* message.c ===================================================================

This module handles processing of completed protocol messages. The associated
header file defines message fields and values.

============================================================================= */
#include "message.h"

/* === LIBRARY HEADERS === */

#include <stddef.h>
#include <stdbool.h>
#include STDIO_H
#include "fsl_lpuart.h"

/* === PROJECT HEADERS === */

#include "delay.h"
#include "gpio_pins.h"
#include "uart_rx.h"

/* === PREPROCESSOR & TYPE DEFINITIONS === */

#define INTERFACE_RESPONSE_LENGTH 	0x02
// #define SENSOR_RESPONSE_LENGTH	0x14

#define SHORT_TEST_DURATION_MS		35u		// FPF2163 over-current blanking time.

typedef enum {
	txHeader,
	txFirmwareVersion,
	txStringPresent,
	txShortStatus,
	txLength,
	txCommand,
	txStringNumber,
	txChecksumMSB,
	txChecksumLSB,

	txMessageSize
} tx_message_index;

typedef unsigned char tx_message[txMessageSize];

/* === FUNCTION DECLARATIONS & PROTOTYPES === */

static void MSG_ProcessMsgToInterface(const rx_message *);
static void MSG_ProcessMsgToSensor(const rx_message *);
static void MSG_TransmitBytes(const void *, size_t);
static bool MSG_PerformShortTest(string_number);

/* === FUNCTION DEFINITIONS === */

/* =============================================================================
Purpose	: Process completed messages received from the transponder.
Inputs	: message - Pointer to the received message.
============================================================================= */
void MSG_ProcessMessage(const rx_message *message)
{
	if ( message )
	{
		switch ( message->header )
		{
			case headerToInterface:
				MSG_ProcessMsgToInterface(message);
				break;

			case headerToSensor:
				MSG_ProcessMsgToSensor(message);
				break;

			default:
				printf("ERROR: Invalid header. [0x%02X]\n", message->header);
				break;
		}
	}
	else puts("ERROR: Message is NULL.");
}

/* =============================================================================
Purpose	: Handle messages to the interface board.
Inputs	: message - Pointer to a received interface message.
============================================================================= */
static void MSG_ProcessMsgToInterface(const rx_message *rxMessage)
{
	/* Initialize message data. */
	tx_message txMessage = {
			[txHeader] 			= headerFromInterface,
			[txFirmwareVersion]	= FIRMWARE_VERSION,
			[txStringPresent]	= PIN_SignalActive(
										STRING_PRESENT(rxMessage->stringNumber)),
			[txLength]			= INTERFACE_RESPONSE_LENGTH,
			[txCommand]			= rxMessage->command,
			[txStringNumber]	= rxMessage->stringNumber,
		};

	/* Perform requested operations. */
	if ( commandReset == rxMessage->command ) NVIC_SystemReset();
			// Does not return; no response required for reset message.

	PIN_SetYellowLEDState(rxMessage->ledControl);
	PIN_SetPortTxEnable(	// Note that this must be enabled for short test.
			PORT_ID(rxMessage->stringNumber));

	if ( commandShortTest == rxMessage->command )
	{
		txMessage[txShortStatus] =
				MSG_PerformShortTest(rxMessage->stringNumber);
		PIN_SetPortTxEnable(portNone);
	}

	/* Calculate checksum... */
	unsigned checksum = 0x0000;
	for ( size_t i = 0; i < sizeof txMessage; ++i ) checksum += txMessage[i];

	txMessage[txChecksumMSB] = ( checksum >> 8u ) & 0xFF;
	txMessage[txChecksumLSB] = checksum & 0xFF;

	/* ...and send! */
	MSG_TransmitBytes(&txMessage, sizeof txMessage);
}

/* =============================================================================
Purpose	: Handle messages to the battery sensors.
Inputs	: message - Pointer to a received sensor message.
============================================================================= */
static void MSG_ProcessMsgToSensor(const rx_message *message)
{
	PIN_SetPortTxEnable(portNone);
		// This is necessary to prevent sensors from receiving unintended data,
		// which has been shown to cause resets. Even though packets are
		// transmitted at a different baud rate and will not form valid (nor
		// properly check-summed) messages as per the sensor protocol.
}

/* =============================================================================
Purpose	: Transmit a message back to the transponder.
Inputs	: bytes - Pointer to the data to transmit.
		  length - Length of the message object pointed to by 'bytes'.
Notes	: Also handles configuration of transmit pins.
============================================================================= */
static void MSG_TransmitBytes(const void *bytes, size_t length)
{
	LPUART_EnableTx(UART_PERIPHERAL, true);		// Grab transmit line,
	PIN_AssertSignal(sensorTxEnable, false);		// prevent sensor interference.

	LPUART_WriteBlocking(UART_PERIPHERAL, bytes, length);
	while (!( kLPUART_TransmissionCompleteFlag
				& LPUART_GetStatusFlags(UART_PERIPHERAL) ));

	LPUART_EnableTx(UART_PERIPHERAL, false);	// Let go of transmit line,
	PIN_AssertSignal(sensorTxEnable, true);			// allow sensors to talk again.
}

/* =============================================================================
Purpose	: Check the transmit line for shorts.
Inputs	: stringNumber - Corresponding sensor port to perform the short test on.
Returns	: [true] if a transmit short is detected on the associated port. [false]
		  otherwise.
Notes	: This function call will block while performing the test. Note that
		  transmission must be enabled on the specified port for the result to
		  be valid.
============================================================================= */
bool MSG_PerformShortTest(string_number stringNumber)
{
	bool testResult = false;

	if ( stringInvalid == stringNumber ) puts(
			"WARNING: String number invalid when performing short test.");
	else
	{
#if BOARD_REVISION > REVISION_ONE_REWORK
		PIN_AssertSignal(shortTest, true);
#endif
		delay_ms(SHORT_TEST_DURATION_MS);
		testResult = PIN_SignalActive(
				SHORT_DETECT(stringNumber));

#if BOARD_REVISION > REVISION_ONE_REWORK
		PIN_AssertSignal(shortTest, false);
#else
		delay_ms(10u);	// Ensure break ends before response is sent.
#endif
	}

	return testResult;
}
