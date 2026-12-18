#ifndef _PD_H_
#define _PD_H_

#include <stdbool.h>

//////////////////////////////////////////////////////////////////////////
// custom board only: usb-c power delivery (stusb4531) and the coil enable.
//
// asks the charger for 20 V, checks the contract and the measured supply, and
// only then raises COIL_ENABLE. keeps watching both and drops COIL_ENABLE if
// either goes away. nothing else may drive COIL_ENABLE.

void pdInit(void);       // negotiates, returns when armed or after a few seconds
void pdDrive(void);      // call from the main loop: watches, retries
void pdStop(void);       // coils off for good
bool pdCoilsArmed(void);

#endif // _PD_H_
