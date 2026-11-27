#include <stdint.h>
#include <stdio.h>
#include "portable.h"

#include "timers.h"

typedef struct {
    uint32_t time;      // period in ms, 0 = inactive
    uint32_t lastTime;
    uint16_t data;
    timerCallback_t callback;
} eventTimer_t;

static eventTimer_t timers[ TIMER_QTY ] = {0,};

// gpioTick() is microseconds and wraps every ~71.6 minutes. dividing it by
// 1000 gives a ms clock that jumps back to 0 at 4294967 instead of wrapping at
// 2^32, which breaks the (t - lastTime) math. accumulate deltas instead so the
// ms clock wraps cleanly at 2^32. call at least once per wrap (main loop does).
uint32_t getSysTime(void) {
    static uint32_t lastUs = 0;
    static uint32_t remUs = 0;
    static uint32_t ms = 0;
    uint32_t now = gpioTick();
    remUs += now - lastUs;   // unsigned, correct across the us wrap
    lastUs = now;
    ms += remUs / 1000;
    remUs %= 1000;
    return ms;
}

void initTimer(timerEvent id, timerCallback_t callback) {
    if ( id >= TIMER_QTY ) return;
    timers[id].callback = callback;
}

void setTimer(timerEvent id, uint32_t ms, uint16_t data) {
    if ( id >= TIMER_QTY ) return;
    eventTimer_t *tmr = &timers[id];
    tmr->time = ms ? ms : 1;
    tmr->lastTime = getSysTime();
    tmr->data = data;
}

void cancelTimer(timerEvent id) {
    if ( id >= TIMER_QTY ) return;
    timers[id].time = 0;
}

bool isActiveTimer(timerEvent id) {
    if ( id >= TIMER_QTY ) return false;
    return timers[id].time != 0;
}

// call from the main loop
void driveTimers(void) {
    for (int i=0; i<TIMER_QTY; i++) {
        eventTimer_t *tmr = &timers[i];
        if ( tmr->time ) {
            uint32_t t = getSysTime();
            if ( (uint32_t)(t - tmr->lastTime) >= tmr->time ) {
                tmr->lastTime = t;
                // the callback may re-arm or cancel this same timer
                if ( tmr->callback ) {
                    tmr->callback( i, tmr->data );
                }
            }
        }
    }
}
