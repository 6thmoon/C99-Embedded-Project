#ifndef DELAY_H_
#define DELAY_H_

#include STDIO_H
#include "fsl_device_registers.h"
#include "fsl_clock.h"

#define SYSTICK_FREQ_HZ	( CLOCK_GetCoreSysClkFreq() / FSL_FEATURE_SYSTICK_EXT_REF_CORE_DIV )
#define MAX_DELAY_MS 	((unsigned) COUNT_TO_MSEC(SysTick_LOAD_RELOAD_Msk, SYSTICK_FREQ_HZ))

/* =============================================================================
Purpose	: Used to temporarily delay execution for a specific duration.
Inputs	: milliseconds - Number of milliseconds to delay. The maximum delay
			  duration is given by the 'MAX_DELAY_MS' macro.
Notes	: The system "SysTick" timer is used to time the delay. As such, calling
		  this function will interfere with any other usage of the system timer
		  at time of execution. This includes other calls to this function.
============================================================================= */
static inline void delay_ms(unsigned milliseconds)
{
	if ( milliseconds > MAX_DELAY_MS )
	{
		printf("WARNING: Unable to delay more than %u milliseconds.\n", MAX_DELAY_MS);
		milliseconds = MAX_DELAY_MS;
	}

	SysTick->LOAD = MSEC_TO_COUNT(milliseconds,	SYSTICK_FREQ_HZ);	// Set initial timer value.
	SysTick->VAL  = 0;												// Reset the counter.
	SysTick->CTRL = SysTick_CTRL_ENABLE_Msk;						// Enable ticks.

	while (!( SysTick_CTRL_COUNTFLAG_Msk & SysTick->CTRL ));		// Count down to zero.

	SysTick->CTRL = 0;												// Disable timer.
}

#endif /* #ifndef DELAY_H_ */
