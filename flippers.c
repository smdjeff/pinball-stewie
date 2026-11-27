#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <assert.h>
#include <unistd.h>
#include "portable.h"

#include "flippers.h"
#include "switches.h"

#define SOLENOID_ON       1
#define SOLENOID_OFF      0
#define SOLENOID_ON_MS    200
#define SOLENOID_HOLD     0.80

static void holdLeftCallback(void) {
    gpioPWM( SOLENOID_FLIPPER_LEFT, 255.0 * SOLENOID_HOLD );
    gpioCancelTimer( TIMER_LEFT_FLIP ); // not in assert(), -DNDEBUG (pico release) removes the call
    // this runs from the main loop, the release runs in interrupt context. if
    // the button let go while we were getting here, don't leave it on hold.
    if ( gpioRead( SWITCH_FLIPPER_LEFT ) != 0 ) {
        gpioWrite( SOLENOID_FLIPPER_LEFT, SOLENOID_OFF );
    }
}

static void holdRightCallback(void) {
    gpioPWM( SOLENOID_FLIPPER_RIGHT, 255.0 * SOLENOID_HOLD );
    gpioCancelTimer( TIMER_RIGHT_FLIP ); // not in assert(), -DNDEBUG (pico release) removes the call
    // this runs from the main loop, the release runs in interrupt context. if
    // the button let go while we were getting here, don't leave it on hold.
    if ( gpioRead( SWITCH_FLIPPER_RIGHT ) != 0 ) {
        gpioWrite( SOLENOID_FLIPPER_RIGHT, SOLENOID_OFF );
    }
}

// interrupt context on the pico, keep it short and no printf
static void switchRightCallback(int gpio, int level, uint32_t tick) {
    if ( level == 0 ) { // pressed, pulled-up switch reads low
        gpioWrite( SOLENOID_FLIPPER_RIGHT, SOLENOID_ON );
        gpioSetTimerFunc( TIMER_RIGHT_FLIP, SOLENOID_ON_MS, holdRightCallback ); // not in assert(), -DNDEBUG (pico release) removes the call
    } else {
        gpioWrite( SOLENOID_FLIPPER_RIGHT, SOLENOID_OFF );
        gpioCancelTimer( TIMER_RIGHT_FLIP ); // not in assert(), -DNDEBUG (pico release) removes the call
    }
}

static void switchLeftCallback(int gpio, int level, uint32_t tick) {
    if ( level == 0 ) { // pressed, pulled-up switch reads low
        gpioWrite( SOLENOID_FLIPPER_LEFT, SOLENOID_ON );
        gpioSetTimerFunc( TIMER_LEFT_FLIP, SOLENOID_ON_MS, holdLeftCallback ); // not in assert(), -DNDEBUG (pico release) removes the call
    } else {
        gpioWrite( SOLENOID_FLIPPER_LEFT, SOLENOID_OFF );
        gpioCancelTimer( TIMER_LEFT_FLIP ); // not in assert(), -DNDEBUG (pico release) removes the call
    }
}

void flippersInit(void) {
    printf("flippersInit()\n");
    gpioSetMode( SOLENOID_FLIPPER_LEFT, PI_OUTPUT );
    gpioSetMode( SOLENOID_FLIPPER_RIGHT, PI_OUTPUT );
    gpioWrite( SOLENOID_FLIPPER_LEFT, SOLENOID_OFF );
    gpioWrite( SOLENOID_FLIPPER_RIGHT, SOLENOID_OFF );

    printf("gpioGetPWMfrequency:%d\n", gpioGetPWMfrequency(SOLENOID_FLIPPER_LEFT) );
    gpioSetPWMfrequency( SOLENOID_FLIPPER_LEFT, 8000 );
    gpioSetPWMfrequency( SOLENOID_FLIPPER_RIGHT, 8000 );

    gpioSetMode( SWITCH_FLIPPER_LEFT, PI_INPUT );
    gpioSetMode( SWITCH_FLIPPER_RIGHT, PI_INPUT );
    gpioSetPullUpDown( SWITCH_FLIPPER_LEFT, PI_PUD_UP );
    gpioSetPullUpDown( SWITCH_FLIPPER_RIGHT, PI_PUD_UP );
    gpioGlitchFilter( SWITCH_FLIPPER_LEFT, 250 );
    gpioGlitchFilter( SWITCH_FLIPPER_RIGHT, 250 );
    flippersEnable( false ); // buttons report to the game until it starts
}

void flippersEnable(bool enable) {
    printf("flippersEnable(%d)\n",enable);
    if ( enable ) {
        gpioSetAlertFunc( SWITCH_FLIPPER_RIGHT, switchRightCallback );
        gpioSetAlertFunc( SWITCH_FLIPPER_LEFT, switchLeftCallback );
    } else {
        // no flipping, but the game still hears the buttons (idle sounds)
        gpioSetAlertFunc( SWITCH_FLIPPER_RIGHT, switchesAlert );
        gpioSetAlertFunc( SWITCH_FLIPPER_LEFT, switchesAlert );
        gpioCancelTimer( TIMER_LEFT_FLIP );
        gpioCancelTimer( TIMER_RIGHT_FLIP );
        gpioWrite( SOLENOID_FLIPPER_LEFT, SOLENOID_OFF );
        gpioWrite( SOLENOID_FLIPPER_RIGHT,SOLENOID_OFF );
    }
}


