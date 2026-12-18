#ifndef _FLIPPERS_H_
#define _FLIPPERS_H_

#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>

void flippersInit(void);

void flippersEnable(bool enable);

// pull-in strength, 0..1 of full (lois mode's flipper energy). scaled again
// for the supply voltage, so 1.0 is an effective 20 V at the coil. below
// some level the flipper won't pull in at all: use flippersEnable(false)
// for "no power", not 0.
void flippersPower(float level);

#endif // _FLIPPERS_H_

