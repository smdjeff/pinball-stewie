
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "portable.h"
#include "game.h"
#include "timers.h"

#include "switches.h"


const char* switchName(int gpio) {
   switch( gpio ) {
       case SWITCH_START:         return "start";
       case SWITCH_FLIPPER_LEFT:  return "flipper_left";
       case SWITCH_FLIPPER_RIGHT: return "flipper_right";
       case SWITCH_LOIS:          return "lois";
       case SWITCH_MEG:           return "meg";
       case SWITCH_PETER:         return "peter";
       case SWITCH_SHOOTER:       return "shooter";
       case SWITCH_BRIAN_CHRIS:   return "brian_chris";
       case SWITCH_CHRIS_BRIAN:   return "chris_brian";
       default: return "?";
   }
}

// switches are pulled up and pulled low when closed: by SWITCH_DRIVE_SIGNAL
// on the pico build, straight to ground on the custom board
bool switchClosed(int gpio) {
    return gpioRead( gpio ) == 0;
}

// single producer (alert callbacks) / single consumer (main loop) ring
#define QUEUE_SIZE 32
typedef struct {
    uint8_t gpio;
    uint8_t level;
} switchEvent_t;
static switchEvent_t queue[ QUEUE_SIZE ];
static volatile uint8_t head = 0;
static volatile uint8_t tail = 0;

void switchesAlert(int gpio, int level, uint32_t tick) {
    // interrupt context on the pico: queue it and get out
    uint8_t next = (head + 1) % QUEUE_SIZE;
    if ( next == tail ) {
        return; // full, drop it
    }
    queue[head].gpio = gpio;
    queue[head].level = level;
    __sync_synchronize(); // event visible before head moves (pigpio thread on the pi)
    head = next;
}

// one hit can still close a mechanical switch more than once (ball rattling
// on a target), ignore closes this soon after the last one
#define REFIRE_MS  150

void switchesDrive(void) {
    static uint32_t lastClosed[ 48 ] = {0,};
    while ( tail != head ) {
        __sync_synchronize();
        switchEvent_t e = queue[tail];
        tail = (tail + 1) % QUEUE_SIZE;
        if ( e.level > 1 ) {
            continue; // pigpio watchdog timeout, not a switch change
        }
        bool closed = ( e.level == 0 );
        if ( closed && e.gpio < 48 ) {
            uint32_t now = getSysTime();
            if ( lastClosed[e.gpio] && (uint32_t)(now - lastClosed[e.gpio]) < REFIRE_MS ) {
                printf("switch %s bounce ignored\n", switchName(e.gpio));
                continue;
            }
            lastClosed[e.gpio] = now ? now : 1;
        }
        printf("switch %s %s\n", switchName(e.gpio), closed ? "closed" : "open");
        gameSwitch( e.gpio, closed );
    }
}

void switchesInit(void) {
    printf("switchesInit()\n");
    int switches[] = {
        SWITCH_START,
        SWITCH_LOIS,
        SWITCH_MEG,
        SWITCH_PETER,
        SWITCH_SHOOTER,
        SWITCH_BRIAN_CHRIS,
        SWITCH_CHRIS_BRIAN
    };
    for (int i=0; i<sizeof(switches)/sizeof(switches[0]); i++) {
        int gpio = switches[i];
        gpioSetMode( gpio, PI_INPUT );
        gpioSetPullUpDown( gpio, PI_PUD_UP );
        gpioGlitchFilter( gpio, 3000 ); // mechanical: steady 3 ms before it counts
        gpioSetAlertFunc( gpio, switchesAlert );
    }
    gpioGlitchFilter( SWITCH_SHOOTER, 5000 );
    // the loop optos don't bounce, and a fast ball only blocks them briefly
    gpioGlitchFilter( SWITCH_BRIAN_CHRIS, 500 );
    gpioGlitchFilter( SWITCH_CHRIS_BRIAN, 500 );
#if defined( SWITCH_DRIVE_SIGNAL )
    gpioSetMode( SWITCH_DRIVE_SIGNAL, PI_OUTPUT );
    gpioWrite( SWITCH_DRIVE_SIGNAL, 0 );
#endif
}
