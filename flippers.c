#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <assert.h>
#include <unistd.h>
#include "portable.h"

#include "flippers.h"
#include "switches.h"

#define SOLENOID_OFF      0
#define SOLENOID_ON_MS    200
#if defined( STEWIE_BOARD_CUSTOM )
#define SOLENOID_HOLD     0.30    // of an effective 20 V, tune on the bench (docs/custom-board.md)
#else
#define SOLENOID_HOLD     0.80
#endif
#define COIL_VOLTS        20.0f   // coil rating, see docs/custom-board.md

// pwm duties (0..255) the switch interrupts use. pull-in is the flipper
// power times the supply scale, hold never above pull-in. set from the main
// loop by flippersPower() / flippersEnable(), read in interrupt context.
static volatile unsigned pullDuty = 255;
static volatile unsigned holdDuty = 255.0 * SOLENOID_HOLD;
static float power = 1.0f;

// coils are rated 20 V. on a higher pd contract (28 V) every coil has to be
// pwm'd down to an effective 20 V: duty = 20 / vbus. boards without a vbus
// adc run the coils from 20 V or less, full duty.
static float supplyScale(void) {
#if defined( ADC_VBUS )
    float volts = coilSupplyVolts();
    if ( volts > COIL_VOLTS ) {
        return COIL_VOLTS / volts;
    }
#endif
    return 1.0f;
}

static void updateDuty(void) {
    float scale = supplyScale();
    unsigned pull = 255.0f * power * scale + 0.5f;
    unsigned hold = 255.0f * SOLENOID_HOLD * scale + 0.5f;
    if ( hold > pull ) hold = pull;
    pullDuty = pull;
    holdDuty = hold;
}

static void holdLeftCallback(void) {
    gpioPWM( SOLENOID_FLIPPER_LEFT, holdDuty );
    gpioCancelTimer( TIMER_LEFT_FLIP ); // not in assert(), -DNDEBUG (pico release) removes the call
    // this runs from the main loop, the release runs in interrupt context. if
    // the button let go while we were getting here, don't leave it on hold.
    if ( gpioRead( SWITCH_FLIPPER_LEFT ) != 0 ) {
        gpioWrite( SOLENOID_FLIPPER_LEFT, SOLENOID_OFF );
    }
}

static void holdRightCallback(void) {
    gpioPWM( SOLENOID_FLIPPER_RIGHT, holdDuty );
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
        gpioPWM( SOLENOID_FLIPPER_RIGHT, pullDuty );
        gpioSetTimerFunc( TIMER_RIGHT_FLIP, SOLENOID_ON_MS, holdRightCallback ); // not in assert(), -DNDEBUG (pico release) removes the call
    } else {
        gpioWrite( SOLENOID_FLIPPER_RIGHT, SOLENOID_OFF );
        gpioCancelTimer( TIMER_RIGHT_FLIP ); // not in assert(), -DNDEBUG (pico release) removes the call
    }
}

static void switchLeftCallback(int gpio, int level, uint32_t tick) {
    if ( level == 0 ) { // pressed, pulled-up switch reads low
        gpioPWM( SOLENOID_FLIPPER_LEFT, pullDuty );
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
        updateDuty(); // pick up the supply voltage (pd contract) at each enable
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



void flippersPower(float level) {
    if ( level < 0.0f ) level = 0.0f;
    if ( level > 1.0f ) level = 1.0f;
    power = level;
    updateDuty();
    printf("flippersPower(%d%%) pull %u hold %u\n", (int)(level * 100.0f + 0.5f), pullDuty, holdDuty);
}
