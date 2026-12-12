#ifndef GPIO_PINS_H_
#define GPIO_PINS_H_

#include <stdbool.h>
#include "message.h"

typedef enum
{
	stringOnePresent,	// 1,
	stringTwoPresent,	// 2,

//	VDD,				// 3,
//	VSS,				// 4,

//	LPUART0_TX,			// 5,
//	LPUART0_RX,			// 6,

#if BOARD_REVISION > REVISION_ONE_REWORK
	shortTest,			// 7,
	txTimerEnable,		// 8,
#endif

	portOneYellowLED,	// 9,
	portOneGreenLED,	// 10,
	portTwoYellowLED,	// 11,
	portTwoGreenLED,	// 12,

	portOneTxEnable,	// 13,
	portTwoTxEnable,	// 14,

	portOneShorted,		// 15,
	portTwoShorted,		// 16,

	sensorTxEnable,		// 17,

#if BOARD_REVISION > REVISION_ONE_REWORK
	mfgTestOne,			// 18,
#endif
//	NMI,				// 19,
//	RESERVED,			// 20,
#if BOARD_REVISION > REVISION_ONE_REWORK
	mfgTestTwo,			// 21,
#endif

//	SWD_CLK,			// 22,
//	RESET,				// 23,
//	SWD_DIO,			// 24,

	pinCount,
	pinInvalid = pinCount
} gpio_pin;

#define STRING_PRESENT(STR_NUM)	( STR_NUM == stringOne ? stringOnePresent \
	: STR_NUM == stringTwo ? stringTwoPresent : pinInvalid )
// #define PORT_TX_ENABLE(STR_NUM)	( STR_NUM == stringOne ? portOneTxEnable
	// : STR_NUM == stringTwo ? portTwoTxEnable : pinInvalid )	// See 'PIN_SetPortTxEnable'.
#define SHORT_DETECT(STR_NUM)	( STR_NUM == stringOne ? portOneShorted \
	: STR_NUM == stringTwo ? portTwoShorted : pinInvalid )

void PIN_InitializeGPIO(unsigned priorityLevel);

bool PIN_SignalActive(gpio_pin);
void PIN_AssertSignal(gpio_pin, bool);

void PIN_SetYellowLEDState(port_id);
void PIN_SetPortTxEnable(port_id);

#endif /* #ifndef GPIO_PINS_H_ */
