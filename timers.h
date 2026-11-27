#ifndef _TIMERS_H_
#define _TIMERS_H_

#include <stdint.h>
#include <stdbool.h>

//////////////////////////////////////////////////////////////////////////
// game event timers, ported from cabin fever (tweenpin timer.c)
//
// these are for game logic, not for hard real-time work. every callback runs
// from the main loop (driveTimers), never in interrupt context, so it's safe
// to do i2c, printf, sounds, etc. inside them.
//
// a timer repeats every `ms` until cancelled. a callback can re-arm its own
// timer with a new time and data to step through a state machine, e.g.
//   setTimer( GAME_TMR, 2000, GAME_BALL_CHECK );
// for a one shot, call cancelTimer() first thing in the callback.
//
// flippers and the lamp matrix refresh stay on the gpioSetTimerFunc
// hardware timers in portable.h since they need tighter timing.

typedef enum {
    ATTRACT_TMR,      // attract mode lamp show
    GAME_TMR,         // ball load / launch / check states
    MODE_TMR,         // per-mode timing (peter countdown, chris column, ...)
    LOOP_TMR,         // brian/chris loop direction timeout
    SHOOTER_TMR,      // shooter solenoid pulse
    DISPLAY_TMR,      // display scrolling, fades and animations
    TIMER_QTY
} timerEvent;

#define ONE_SECOND   1000
#define TWO_SECONDS  2000

typedef void (*timerCallback_t)(timerEvent id, uint16_t data);

void initTimer(timerEvent id, timerCallback_t callback);
void setTimer(timerEvent id, uint32_t ms, uint16_t data);
void cancelTimer(timerEvent id);
bool isActiveTimer(timerEvent id);
void driveTimers(void);

uint32_t getSysTime(void); // milliseconds, wraps

#endif // _TIMERS_H_
