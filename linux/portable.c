#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <termios.h>
#include <sys/select.h>

#include "portable.h"

//////////////////////////////////////////////////////////////////////////
// desktop simulation of the pigpio api
//
// everything runs single threaded from the main loop (deferredTimers), the
// same way the pico does. switches come from the keyboard (or a piped script):
//
//   s  start button        d  ball drains into the shooter lane
//   l  lois    m  meg    p  peter
//   b  brian loop (brian_chris then chris_brian optos)
//   c  chris loop (chris_brian then brian_chris optos)
//   z  left flipper     x  right flipper
//   k  toggle a stuck shooter (launches don't move the ball)
//   .  pause 500ms (for scripts)     q  quit
//
// the ball starts in the shooter lane. firing SOLENOID_SHOOTER moves it out.

#define GPIO_QTY 41

static int gpioState[ GPIO_QTY ] = {0,};
static gpioAlertFunc_t alerts[ GPIO_QTY ] = {0,};
static bool shooterStuck = false;

uint32_t gpioTick(void) {
    struct timespec ts;
    clock_gettime( CLOCK_MONOTONIC, &ts );
    return (uint32_t)( (uint64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000 );
}

static uint32_t ms(void) {
    // straight from the clock, not gpioTick()/1000 (that jumps back to 0 at
    // 4294967 ms instead of wrapping at 2^32)
    struct timespec ts;
    clock_gettime( CLOCK_MONOTONIC, &ts );
    return (uint32_t)( (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000 );
}

// queue of future switch changes, so key presses become press + release
#define EVENTS 64
typedef struct {
    uint32_t at;
    uint8_t gpio;
    uint8_t level;
} simEvent_t;
static simEvent_t events[ EVENTS ];
static int eventCount = 0;
static uint32_t scriptTime = 0; // when the next key's events start

static void schedule(uint32_t at, int gpio, int level) {
    if ( eventCount < EVENTS ) {
        events[ eventCount++ ] = (simEvent_t){ at, gpio, level };
    }
}

static void setSwitch(int gpio, int level) {
    if ( gpioState[gpio] != level ) {
        gpioState[gpio] = level;
        if ( alerts[gpio] ) {
            alerts[gpio]( gpio, level, gpioTick() );
        }
    }
}

static void press(int gpio, int holdMs) {
    schedule( scriptTime, gpio, 0 );
    schedule( scriptTime + holdMs, gpio, 1 );
    scriptTime += holdMs + 50;
}

static void key(int ch) {
    static bool started = false;
    uint32_t now = ms();
    // scriptTime starts at 0, which isn't "in the past" by wrap math once the
    // ms clock is over 2^31, so the first key has to set it explicitly
    if ( !started || (int32_t)(scriptTime - now) < 0 ) {
        scriptTime = now;
        started = true;
    }
    switch ( ch ) {
        case 's': press( SWITCH_START, 50 ); break;
        case 'l': press( SWITCH_LOIS, 30 ); break;
        case 'm': press( SWITCH_MEG, 30 ); break;
        case 'p': press( SWITCH_PETER, 30 ); break;
        case 'b': press( SWITCH_BRIAN_CHRIS, 20 ); press( SWITCH_CHRIS_BRIAN, 20 ); break;
        case 'c': press( SWITCH_CHRIS_BRIAN, 20 ); press( SWITCH_BRIAN_CHRIS, 20 ); break;
        case 'z': press( SWITCH_FLIPPER_LEFT, 300 ); break;
        case 'x': press( SWITCH_FLIPPER_RIGHT, 300 ); break;
        case 'd': schedule( scriptTime, SWITCH_SHOOTER, 0 ); scriptTime += 50; break;
        case 'k':
            shooterStuck = !shooterStuck;
            printf("sim: shooter %s\n", shooterStuck ? "stuck" : "ok");
            break;
        case '.': scriptTime += 500; break;
        case 'q': raise( SIGINT ); break;
        default: break;
    }
}

static struct termios savedTermios;
static bool rawMode = false;
static bool stdinOpen = true;

static void restoreTerminal(void) {
    if ( rawMode ) {
        tcsetattr( STDIN_FILENO, TCSANOW, &savedTermios );
    }
}

static void pollKeyboard(void) {
    while ( stdinOpen ) {
        fd_set fds;
        FD_ZERO( &fds );
        FD_SET( STDIN_FILENO, &fds );
        struct timeval tv = {0, 0};
        if ( select( STDIN_FILENO + 1, &fds, NULL, NULL, &tv ) <= 0 ) {
            return;
        }
        char ch;
        if ( read( STDIN_FILENO, &ch, 1 ) != 1 ) {
            stdinOpen = false; // end of a piped script, quit once it has played out
            key( '.' ); key( '.' ); key( '.' ); key( '.' );
            schedule( scriptTime, 0xff, 0 );
            return;
        }
        key( ch );
    }
}

void deferredTimers(void);

//////////////////////////////////////////////////////////////////////////
// timers (gpioSetTimerFunc), polled from the main loop like the pico DSRs

typedef struct {
    uint32_t period;
    uint32_t last;
    gpioTimerFunc_t callback;
} simTimer_t;
static simTimer_t timers[ 10 ] = {0,};

int gpioSetTimerFunc(unsigned id, unsigned millis, gpioTimerFunc_t f) {
    if ( id >= sizeof(timers)/sizeof(timers[0]) ) return 1;
    timers[id].period = millis;
    timers[id].last = ms();
    timers[id].callback = millis ? f : 0;
    return 0;
}

void deferredTimers(void) {
    pollKeyboard();

    uint32_t now = ms();
    for (int i=0; i<eventCount; ) {
        if ( (int32_t)(now - events[i].at) >= 0 ) {
            simEvent_t e = events[i];
            events[i] = events[ --eventCount ];
            if ( e.gpio == 0xff ) {
                raise( SIGINT );
            } else {
                setSwitch( e.gpio, e.level );
            }
        } else {
            i++;
        }
    }

    for (int i=0; i<sizeof(timers)/sizeof(timers[0]); i++) {
        simTimer_t *t = &timers[i];
        if ( t->callback && (uint32_t)(now - t->last) >= t->period ) {
            t->last = now;
            t->callback();
        }
    }

    usleep( 1000 );
}

//////////////////////////////////////////////////////////////////////////
// gpio

int gpioInitialise(void) {
    printf("gpioInitialise (desktop simulation)\n");
    printf("keys: s=start d=drain l/m/p=lois/meg/peter b/c=brian/chris loop z/x=flippers k=stuck shooter q=quit\n");
    if ( isatty( STDIN_FILENO ) ) {
        tcgetattr( STDIN_FILENO, &savedTermios );
        struct termios raw = savedTermios;
        raw.c_lflag &= ~(ICANON | ECHO);
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        tcsetattr( STDIN_FILENO, TCSANOW, &raw );
        rawMode = true;
        atexit( restoreTerminal );
    }
    for (int i=0; i<GPIO_QTY; i++) {
        gpioState[i] = 1; // inputs pulled up, switches open
    }
    gpioState[ SWITCH_SHOOTER ] = 0; // ball starts in the shooter lane
    return 0;
}

int gpioSetMode(unsigned gpio, unsigned mode) {
    if ( mode == PI_OUTPUT && gpio < GPIO_QTY ) {
        gpioState[gpio] = 0;
    }
    return 0;
}

int gpioSetAlertFunc(unsigned gpio, gpioAlertFunc_t f) {
    if ( gpio < GPIO_QTY ) {
        alerts[gpio] = f;
    }
    return 0;
}

void* gpioStartThread(gpioThreadFunc_t f, void *userdata) {
    return 0;
}

static const char* outputName(unsigned gpio) {
    switch ( gpio ) {
        case SOLENOID_FLIPPER_LEFT:  return "flipper_left";
        case SOLENOID_FLIPPER_RIGHT: return "flipper_right";
        case SOLENOID_SHOOTER:       return "shooter";
        case LAMP_PLAYFIELD:         return "lamp_playfield";
        case LAMP_SHOOT_AGAIN:       return "lamp_shoot_again";
        default: return 0;
    }
}

int gpioWrite(unsigned gpio, unsigned level) {
    if ( gpio >= GPIO_QTY ) return 1;
    const char *name = outputName( gpio );
    if ( name && gpioState[gpio] != level ) {
        printf("sim: %s %s\n", name, level ? "on" : "off");
    }
    gpioState[gpio] = level;

    // the shooter kicks the ball out of the lane
    if ( gpio == SOLENOID_SHOOTER && level && !shooterStuck && gpioState[SWITCH_SHOOTER] == 0 ) {
        schedule( ms() + 20, SWITCH_SHOOTER, 1 );
    }
    return 0;
}

int gpioRead(unsigned gpio) {
    if ( gpio >= GPIO_QTY ) return 0;
    return gpioState[gpio];
}

int gpioSetPullUpDown(unsigned gpio, unsigned pud) {
    return 0;
}

int gpioPWM(unsigned user_gpio, unsigned dutycycle) {
    return 0;
}

int gpioSetPWMfrequency(unsigned gpio, unsigned frequency) {
    return 0;
}

int gpioGetPWMfrequency(unsigned gpio) {
    return 0;
}

int gpioCfgClock(unsigned micros, unsigned peripheral, unsigned source) {
    return 0;
}

int gpioGlitchFilter(unsigned user_gpio, unsigned steady) {
    return 0;
}

//////////////////////////////////////////////////////////////////////////
// i2c, quiet (the display prints its text instead)

int i2cWriteByteData(unsigned id, unsigned i2cReg, unsigned bVal) {
    char data[2];
    data[0] = i2cReg;
    data[1] = bVal;
    return i2cWriteDevice( id, data, sizeof(data) );
}

int i2cWriteDevice(unsigned handle, char *buf, unsigned count) {
    return 0;
}

int i2cOpen(unsigned i2cBus, unsigned i2cAddr, unsigned i2cFlags) {
    return 1 + i2cBus;
}
