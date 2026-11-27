#ifndef _SWITCHES_H_
#define _SWITCHES_H_

#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>

// playfield switches (not flippers, those are handled directly in flippers.c)
//
// like cabin fever's slow switches: the gpio alert (interrupt context on the
// pico) only queues the change, and switchesDrive() hands it to the game from
// the main loop.

void switchesInit(void);
void switchesDrive(void);
// gpio alert that queues the change for switchesDrive(). the flippers use it
// between games, so the game can still see the buttons.
void switchesAlert(int gpio, int level, uint32_t tick);
bool switchClosed(int gpio);
const char* switchName(int gpio);

#endif // _SWITCHES_H_
