#ifndef _PORTABLE_H_
#define _PORTABLE_H_

//////////////////////////////////////////////////////////////////////////
// pin map, one header per hardware. the build picks one (see CMakeLists.txt,
// STEWIE_BOARD), the pico in its adapter is the default.

#if defined( STEWIE_BOARD_CUSTOM )
  #include "boards/pins-stewie-board.h"   // hardware/stewie-board, rp2350b
#else
  #include "boards/pins-pico.h"           // pico + pico 2 pi adapter + bonnets
#endif

// https://github.com/joan2937/pigpio/issues/397
#define gpioCancelTimer(t) gpioSetTimerFunc(t,PI_MIN_MS,0)
#define deferredTimers()    do {} while(0) // real pigpio runs timers in its own threads

#define TIMER_LEFT_FLIP     0
#define TIMER_RIGHT_FLIP    1
#define TIMER_MATRIX        2
#define TIMER_BLINK         3
#define TIMER_4             4   // free (attract moved to timers.c)
#define TIMER_5             5   // free (shooter moved to timers.c)
#define TIMER_6             6
#define TIMER_7             7
#define TIMER_8             8
#define TIMER_9             9
    


    
///////////////////////////////////////////////////////////////////////////
// poorman's hardware abstraction layer 
// 
// basically a pigpio compliant api that allows for all 3 of the following targets:
//
// 1. raspberry pi
// 2. desktop (hardware is just stdio)
// 3. pi pico


#if defined( RASPBERRY )
  
    // we're using the real PiGpio C library
    #include <pigpio.h> // http://abyz.me.uk/rpi/pigpio/

#else 

    // we're using a local compliant glue layer
    // desktop or pico

    // pico and desktop timer callbacks are run from the main loop
    #undef deferredTimers
    void deferredTimers(void);

    #if defined( RASPBERRY_PICO )

        #include "pico/stdlib.h" // defs RASPBERRYPI_PICO
        void haltPico(void);

    #endif

    #define PI_MIN_MS    0
    #define PI_INPUT     0
    #define PI_OUTPUT    1
    #define PI_PUD_OFF   0
    #define PI_PUD_DOWN  1
    #define PI_PUD_UP    2
    #define RISING_EDGE  0
    #define FALLING_EDGE 1
        

    typedef void (*gpioTimerFunc_t)    (void);
    typedef void (*gpioAlertFunc_t)    (int gpio, int level, uint32_t tick);
    typedef void *(gpioThreadFunc_t)   (void*);

    uint32_t gpioTick(void); // microseconds since boot, wraps
    int gpioCfgClock(unsigned micros, unsigned peripheral, unsigned source);
    int gpioInitialise(void);
    void* gpioStartThread(gpioThreadFunc_t f, void *userdata);
    int gpioSetMode(unsigned gpio, unsigned mode);
    int gpioSetTimerFunc(unsigned timer, unsigned millis, gpioTimerFunc_t f);
    int gpioSetAlertFunc(unsigned user_gpio, gpioAlertFunc_t f);
    int gpioGlitchFilter(unsigned user_gpio, unsigned steady);
    int gpioWrite(unsigned gpio, unsigned level);
    int gpioRead(unsigned gpio);
    int gpioSetPullUpDown(unsigned gpio, unsigned pud);
    int gpioPWM(unsigned user_gpio, unsigned dutycycle);
    int gpioSetPWMfrequency(unsigned gpio, unsigned frequency);
    int gpioGetPWMfrequency(unsigned gpio);
    int i2cWriteByteData(unsigned handle, unsigned i2cReg, unsigned bVal);
    int i2cWriteDevice(unsigned handle, char *buf, unsigned count);
    int i2cOpen(unsigned i2cBus, unsigned i2cAddr, unsigned i2cFlags);

    #if defined( ADC_VBUS )
    float coilSupplyVolts(void); // switched vbus, the coil supply (custom board)
    #endif
    #if defined( PD_SDA )
    // these two time out instead of hanging on a stuck bus
    int i2cReadI2CBlockData(unsigned handle, unsigned i2cReg, char *buf, unsigned count); // bytes read, < 0 error
    int i2cWriteI2CBlockData(unsigned handle, unsigned i2cReg, char *buf, unsigned count); // 0 ok, < 0 error
    #endif

#endif

#endif // _PORTABLE_H_

// pico sdk's assert leaves something to be desired, so...
#if defined( RASPBERRY_PICO )
  #undef assert
  #define assert(condition) if (!(condition)) { printf("assert %s line %d\n", __FILE__, __LINE__); haltPico(); }
#endif


