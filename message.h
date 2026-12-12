#ifndef MESSAGE_H_
#define MESSAGE_H_

#define VERSION_MAJOR 			0		// Most significant nibble of version number byte.
#define VERSION_MINOR 			C		// Least significant nibble (in hexadecimal).

#define VERSION_NUMBER			CONCATENATE(0x, CONCATENATE(VERSION_MAJOR, VERSION_MINOR))
#define VERSION_STRING			STRINGIFY(VERSION_MAJOR) "." STRINGIFY(VERSION_MINOR)

#define VERSION_DEBUG_FLAG		0x80	// Most significant bit of the firmware version field is
#ifdef NDEBUG								// reserved to indicate whether this is a 'debug' build.
	#define FIRMWARE_VERSION 	VERSION_NUMBER
#else
	#define FIRMWARE_VERSION 	VERSION_NUMBER | VERSION_DEBUG_FLAG
#endif

#define CONCATENATE(X, Y)		CONCATENATE__(X, Y)		// Operates on macro identifiers.
#define CONCATENATE__(A, B)		A ## B					// Macros have been expanded at this point.

#define STRINGIFY(MACRO) 		STRINGIFY__(MACRO)		// Expands macro to get text representation.
#define STRINGIFY__(TEXT) 		#TEXT					// Converts text to string literal.

#define PORT_ID(STRING_NUM) ( STRING_NUM > 0 ? 0x01 << ( STRING_NUM - 1 ) : 0x00 )

typedef enum {
	headerToInterface 		= 0xA5,
	headerFromInterface		= 0x5A,
	headerToSensor			= 0x55,
	headerFromSensor		= 0xAA
} message_header;

typedef enum {
	stringInvalid,
	stringOne,
	stringTwo
} string_number;

typedef enum {
	portNone				= PORT_ID(stringInvalid),
	portOne					= PORT_ID(stringOne),
	portTwo					= PORT_ID(stringTwo),

	portBoth				= portOne | portTwo,
	portControlAuto			= 0x80
} port_id;

typedef enum {
	macAddressHighByte,
	macAddressMiddleByte,
	macAddressLowByte,
	macAddressSize			// Only the last three octets are sent.
} mac_address_index;

typedef enum {
	// Message to interface:
	commandShortTest		= 0xB0,
	commandStringSelect 	= 0xC0,
	// Message to sensor:
	commandGetData 			= 0x20,
	commandAdmittance		= 0xC0,
	// Both:
	commandReset			= 0xFE
} command_type;

/*	// Unused... see below.
	typedef enum {
		sensorOne			= 0x01,
		sensorTwo			= 0x02,
		sensorThree			= 0x03,
		sensorFour			= 0x04
	} sensor_address;

	typedef enum {
		ledNormal			= 0x01,
		ledGreenOn			= 0x02,
		ledRedOn			= 0x03,
		ledFlashGreen		= 0x04,
		ledFlashRed			= 0x05,
		ledFlashGreenAndRed	= 0x06,
	} led_ctrl;

	typedef enum {
		measureStageOne		= 0x01,
		measureStageTwo		= 0x02,
		measurementReturn	= 0x03,
		testStageOne		= 0x04,
		testStageTwo		= 0x05
	} admittance_ctrl;
*/

typedef struct {
	message_header 			header;
	string_number			stringNumber;
	command_type			command;
	union {								// Member to use is dependent upon header value.
		port_id				ledControl;		// Message to interface.
		struct {							// Message to sensor.
			unsigned char	macAddress[macAddressSize];
			unsigned char	sensorAddress;		// Currently unused. Enumerations & validation
			unsigned char	sensorControl; 			// of values can be added later if needed.
		};
	};
} rx_message;

void MSG_ProcessMessage(const rx_message *);

#endif /* #ifndef MESSAGE_H_ */
