/* parser.c ====================================================================

This file implements a state machine for parsing of messages based on the
battery sensor/interface protocol. Refer to associated documentation.

Note that this module is responsible for both initializing and refreshing the
COP watchdog peripheral. One of the reserved IRQ numbers is also repurposed
for use in triggering parser requests.

============================================================================= */
#include "parser.h"

/* === LIBRARY HEADERS === */

#include <stddef.h>
#include STDIO_H
#include "MKL03Z4.h"
#include "fsl_common.h"
#include "fsl_cop.h"

/* === PROJECT HEADERS === */

#include "uart_rx.h"
#include "message.h"

/* === PREPROCESSOR & TYPE DEFINITIONS === */

#define SOFTWARE_IRQn			Reserved25_IRQn			// Used to process received bytes at a
#define SOFTWARE_IRQ_HANDLER	Reserved25_IRQHandler		// lower priority level.

#define INTERFACE_MSG_LENGTH	0x02
#define SENSOR_MSG_LENGTH		0x07

typedef enum {
	parseBegin,

	parseHeader = parseBegin,
	parseMACHighByte,
	parseMACMiddleByte,
	parseMACLowByte,
	parseLEDControl,
	parseMessageLength,
	parseCommand,
	parseStringNumber,
	parseReservedByte,
	parseSensorAddress,
	parseSensorControl,
	parseChecksumMSB,
	parseChecksumLSB,

	parseComplete,
	parseFailure
} parse_state;

typedef struct {
	parse_state			state;
	unsigned			checksum;
	size_t				length;
	rx_message			message;
} parse_info;

#define PARSE_FUNCTION(IDENTIFIER) void IDENTIFIER(const unsigned char BYTE, parse_info *PARSER)
typedef PARSE_FUNCTION((* parse_function));

#define PARSE_ERROR(MESSAGE) printf("ERROR: " MESSAGE " [0x%02X]\n", BYTE)

/* === FUNCTION DECLARATIONS & PROTOTYPES === */

static void PARSER_Reset(parse_info *, size_t *);
static void PARSER_HandleByte(unsigned char, parse_info *);

static PARSE_FUNCTION(PARSER_ParseHeader);
static PARSE_FUNCTION(PARSER_ParseMACHighByte);
static PARSE_FUNCTION(PARSER_ParseMACMiddleByte);
static PARSE_FUNCTION(PARSER_ParseMACLowByte);
static PARSE_FUNCTION(PARSER_ParseLEDControl);
static PARSE_FUNCTION(PARSER_ParseMessageLength);
static PARSE_FUNCTION(PARSER_ParseCommand);
static PARSE_FUNCTION(PARSER_ParseStringNumber);
static PARSE_FUNCTION(PARSER_ParseReservedByte);
static PARSE_FUNCTION(PARSER_ParseSensorAddress);
static PARSE_FUNCTION(PARSER_ParseSensorControl);
static PARSE_FUNCTION(PARSER_ParseChecksumMSB);
static PARSE_FUNCTION(PARSER_ParseChecksumLSB);

/* === FUNCTION DEFINITIONS === */

/* =============================================================================
Purpose	: Configure software interrupt for processing of received bytes.
Inputs	: priorityLevel - Priority level to parse received messages at.
Notes	: Also initializes the COP peripheral to provide a watchdog timer.
		  This function must be called within 1024 milliseconds of boot-up to
		  prevent the watchdog from triggering due to default register
		  configuration (see Cortex-M0+ documentation). An alternative is to
		  predefine the 'DISABLE_WDOG' macro for the build in order to
		  permanently disable the timer during system initialization.
============================================================================= */
void PARSER_Initialize(unsigned priorityLevel)
{
	COP_Init(SIM, &(cop_config_t){
			.enableWindowMode 	= false,
			.clockSource 		= kCOP_LpoClock,		// Use the longest timeout available.
			.timeoutMode 		= kCOP_LongTimeoutMode,		// Approximately 4 minutes, 22 seconds.
			.timeoutCycles 		= kCOP_2Power10CyclesOr2Power18Cycles,
			.enableStop 		= true,
#ifdef NDEBUG											// Don't reset when halted on debug builds.
			.enableDebug 		= true
#endif
		});

	NVIC_SetPriority(SOFTWARE_IRQn, priorityLevel);
	EnableIRQ(SOFTWARE_IRQn);
}

/* =============================================================================
Purpose	: Signal that new bytes have been added to the UART queue.
Notes	: Should be called whenever a new byte is received. If the parser IRQ
		  handler is already executing at such time, then it will be re-entered
		  upon completion. In this way, it is ensured that all queued bytes will
		  eventually be processed.
============================================================================= */
void PARSER_SetBytesPending(void)
{
	NVIC_SetPendingIRQ(SOFTWARE_IRQn);
}

/* =============================================================================
Purpose	: Process pending bytes in the UART queue.
Notes	: Interfaces the UART queue with the message parser state machine.
============================================================================= */
void SOFTWARE_IRQ_HANDLER(void)
{
	static parse_info parseInfo = { .state = parseBegin };
	static size_t parseIndex = 0;	// Index into the UART queue.

#define RESET_PARSER ( PARSER_Reset(&parseInfo, &parseIndex) )

	// Note: IRQ only triggers once, regardless of the number of bytes received.
	while ( parseIndex < UART_GetQueueLength() )
	{
		unsigned char rxByte = UART_ReadQueuedByte(parseIndex);
		if ( UART_TimeoutOccurred(parseIndex) )
		{
			if ( parseInfo.state > parseMessageLength ) printf(
					"WARNING: Timeout occurred while parsing byte %u of message."
					"\n", parseIndex);
			RESET_PARSER;
		}

		PARSER_HandleByte(rxByte, &parseInfo);
		++parseIndex;

		switch ( parseInfo.state )
		{
			case parseFailure:	// Discard start byte and try again.
				parseIndex = 1u;
				RESET_PARSER;
				break;

			case parseComplete:	// Handle completed message.
				MSG_ProcessMessage(&parseInfo.message);
				RESET_PARSER;
				break;

			default:			// Nothing to do, still parsing.
				break;
		}
	}

#undef RESET_PARSER
}

/* =============================================================================
Purpose	: Resets the parser state, discarding previously parsed bytes.
Inputs	: parseInfo - Points to the parser information structure. Will be reset
			  to the initial state.
		  parseIndex - Index into the UART queue. Based on this parameter,
		  	  previous bytes will be discarded.
Outputs : Both 'parseIndex' and 'parseInfo' are modified by this function.
Notes	: If bytes were removed from the UART queue, then the program state has
		  advanced, and the COP/watchdog timer will be reset.
============================================================================= */
static void PARSER_Reset(parse_info *parseInfo, size_t *parseIndex)
{
	if ( UART_AdvanceQueue(*parseIndex) ) COP_Refresh(SIM);
	*parseIndex = 0;

	parseInfo->state = parseBegin;
}

/* =============================================================================
Purpose	: Feed a single byte to the parser state machine.
Inputs	: rxByte - The byte to parse.
Outputs	: parseInfo - Points to a structure containing the current parser state
		  	  information. This is updated during the function call.
Notes	: Upon successful completion of message parsing 'parseInfo->state' will
		  be set to 'parseComplete' and 'parseInfo->message' will contain valid
		  parsed message data. If any parsed bytes are determined to be invalid,
		  this value will instead be 'parseFailure' upon returning. The parser
		  state must then be set to 'parseBegin' in order to start parsing a new
		  message.
============================================================================= */
static void PARSER_HandleByte(unsigned char rxByte, parse_info *parseInfo)
{
	static const parse_function jumpTable[] = {
			[parseHeader] 			= PARSER_ParseHeader,
			[parseMACHighByte]		= PARSER_ParseMACHighByte,
			[parseMACMiddleByte]	= PARSER_ParseMACMiddleByte,
			[parseMACLowByte]		= PARSER_ParseMACLowByte,
			[parseLEDControl] 		= PARSER_ParseLEDControl,
			[parseMessageLength] 	= PARSER_ParseMessageLength,
			[parseCommand] 			= PARSER_ParseCommand,
			[parseStringNumber] 	= PARSER_ParseStringNumber,
			[parseReservedByte]		= PARSER_ParseReservedByte,
			[parseSensorAddress]	= PARSER_ParseSensorAddress,
			[parseSensorControl]	= PARSER_ParseSensorControl,
			[parseChecksumMSB] 		= PARSER_ParseChecksumMSB,
			[parseChecksumLSB] 		= PARSER_ParseChecksumLSB,
		};

	if ( parseInfo && parseInfo->state < ARRAY_SIZE(jumpTable) )
	{
		const parse_function parseFunction = jumpTable[parseInfo->state];

		if ( parseBegin == parseInfo->state )
		{	// Reset parser checksum.
			parseInfo->checksum = 0;
		}

		parseInfo->state = parseFailure;		// Parse function will advance state upon success.
		if ( parseFunction ) parseFunction(rxByte, parseInfo);
	}
	else puts("ERROR: Invalid parser state.");
}

/* =============================================================================
Purpose	: Parse the message header.
Notes	: This value determines the intended recipient of the message - sensor
		  or interface board. As such, the value must be validated.
============================================================================= */
static PARSE_FUNCTION(PARSER_ParseHeader)
{
	switch ( BYTE )
	{
		case headerToInterface:
			PARSER->state = parseLEDControl;
			break;

		case headerToSensor:
			PARSER->state = parseMACHighByte;
			break;

		default:
		//	PARSE_ERROR("Invalid header value.");
			return;
	}

	PARSER->message.header = BYTE;
	PARSER->checksum += BYTE;
}

/* =============================================================================
Purpose	: Parse the MAC address high byte.
Notes	: Only valid for message to sensor.
============================================================================= */
static PARSE_FUNCTION(PARSER_ParseMACHighByte)
{
	PARSER->message.macAddress[macAddressHighByte] = BYTE;
	PARSER->checksum += BYTE;

	PARSER->state = parseMACMiddleByte;
}

/* =============================================================================
Purpose	: Parse the MAC address middle byte.
Notes	: Only valid for message to sensor.
============================================================================= */
static PARSE_FUNCTION(PARSER_ParseMACMiddleByte)
{
	PARSER->message.macAddress[macAddressMiddleByte] = BYTE;
	PARSER->checksum += BYTE;

	PARSER->state = parseMACLowByte;
}

/* =============================================================================
Purpose	: Parse the MAC address low byte.
Notes	: Only valid for message to sensor.
============================================================================= */
static PARSE_FUNCTION(PARSER_ParseMACLowByte)
{
	PARSER->message.macAddress[macAddressLowByte] = BYTE;
	PARSER->checksum += BYTE;

	PARSER->state = parseMessageLength;
}

/* =============================================================================
Purpose	: Parse the port LED control value.
Notes	: Only valid for message to interface board.
============================================================================= */
static PARSE_FUNCTION(PARSER_ParseLEDControl)
{
	switch ( BYTE )
	{
		case portOne:
		case portTwo:
		case portBoth:
		case portControlAuto:
			PARSER->message.ledControl = BYTE;
			break;

		default:
			PARSER->message.ledControl = portNone;
			break;
	}

	PARSER->checksum += BYTE;
	PARSER->state = parseMessageLength;
}

/* =============================================================================
Purpose	: Parse the message length.
Notes	: Value must be validated but is currently unused, as the existing
		  protocol does not support variable length messages.
============================================================================= */
static PARSE_FUNCTION(PARSER_ParseMessageLength)
{
	switch ( PARSER->message.header )
	{
		case headerToInterface:
			if ( BYTE != INTERFACE_MSG_LENGTH )
			{
			//	PARSE_ERROR("Invalid length for interface message.");
				return;
			}

			PARSER->state = parseCommand;
			break;

		case headerToSensor:
			if ( BYTE != SENSOR_MSG_LENGTH )
			{
			//	PARSE_ERROR("Invalid length for sensor message.");
				return;
			}

			PARSER->state = parseStringNumber;
			break;

		default:
			PARSE_ERROR("Unable to determine appropriate length.");
			break;
	}

	PARSER->length = BYTE;
	PARSER->checksum += BYTE;
}

/* =============================================================================
Purpose	: Parse the message command.
Notes	: Must be validated as per the protocol specification. Note that
		  different message types (sensor/interface) use different commands, but
		  the values overlap somewhat.
============================================================================= */
static PARSE_FUNCTION(PARSER_ParseCommand)
{
	switch ( PARSER->message.header )
	{
		case headerToInterface:
			if ( commandStringSelect != BYTE
					&& commandShortTest != BYTE
					&& commandReset != BYTE )
			{
				PARSE_ERROR("Invalid command for message to interface.");
				return;
			}

			PARSER->state = parseStringNumber;
			break;

		case headerToSensor:
			if ( commandGetData != BYTE
					&& commandAdmittance != BYTE
					&& commandReset != BYTE )
			{
				PARSE_ERROR("Invalid command for message to sensor.");
				return;
			}

			PARSER->state = parseSensorControl;
			break;

		default:
			PARSE_ERROR("Unable to determine appropriate command value.");
			break;
	}

	PARSER->message.command = BYTE;
	PARSER->checksum += BYTE;
}

/* =============================================================================
Purpose	: Parse the battery string/port number.
============================================================================= */
static PARSE_FUNCTION(PARSER_ParseStringNumber)
{
	switch ( BYTE )
	{
		case stringOne:
		case stringTwo:
			PARSER->message.stringNumber = BYTE;
			break;

		default:
			PARSER->message.stringNumber = stringInvalid;
			break;
	}

	PARSER->checksum += BYTE;

	switch ( PARSER->message.header )
	{
		case headerToInterface:	PARSER->state = parseChecksumMSB;
			break;
		case headerToSensor:	PARSER->state = parseReservedByte;
			break;
		default:				puts("ERROR: Unable to determine next state.");
			break;
	}
}

/* =============================================================================
Purpose	: Process the reserved byte. Unused, but still needed for checksum.
============================================================================= */
static PARSE_FUNCTION(PARSER_ParseReservedByte)
{
	PARSER->checksum += BYTE;
	PARSER->state = parseSensorAddress;
}

/* =============================================================================
Purpose	: Parse the sensor address. Correlates to battery number.
Notes	: Only used in messages to the sensors.
============================================================================= */
static PARSE_FUNCTION(PARSER_ParseSensorAddress)
{
	PARSER->message.sensorAddress = BYTE;
	PARSER->checksum += BYTE;

	PARSER->state = parseCommand;
}

/* =============================================================================
Purpose	: Parse the battery sensor control value.
Notes	: Only used in messages to the sensors.
============================================================================= */
static PARSE_FUNCTION(PARSER_ParseSensorControl)
{
	PARSER->message.sensorControl = BYTE;
	PARSER->checksum += BYTE;

	PARSER->state = parseChecksumMSB;
}

/* =============================================================================
Purpose	: Parse and validate the most significant byte of the checksum.
============================================================================= */
static PARSE_FUNCTION(PARSER_ParseChecksumMSB)
{
	unsigned char checksumMSB = ( PARSER->checksum >> 8u ) & 0xFF;
	if ( BYTE == checksumMSB  )
	{
		PARSER->state = parseChecksumLSB;
	}
	else PARSE_ERROR("Checksum MSB does not match.");
}

/* =============================================================================
Purpose	: Parse and validate the least significant byte of the checksum.
============================================================================= */
static PARSE_FUNCTION(PARSER_ParseChecksumLSB)
{
	unsigned char checksumLSB = PARSER->checksum & 0xFF;
	if ( BYTE == checksumLSB  )
	{
		PARSER->state = parseComplete;
	}
	else PARSE_ERROR("Checksum LSB does not match.");
}
