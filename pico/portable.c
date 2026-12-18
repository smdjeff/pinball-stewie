#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#include <pthread.h>

#include "pico/stdlib.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"
#include "hardware/clocks.h"
#include "hardware/i2c.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"

#include "../portable.h"
#if defined( ADC_VBUS )
#include "hardware/adc.h"
#endif

// portability layer, making the raspberrypi pico fit the pigpio api from regular pi

static int64_t halt_alarm(alarm_id_t id, void *user_data) {
  watchdog_enable(100,false);
  for (;;) { __wfi(); };
}

void haltPico(void) {
  // delay for stdio flush
  add_alarm_in_ms( 1000, halt_alarm, 0/*user_data*/, true/*fire_if_past*/ );
}
    
int usleep(useconds_t usec) {
    busy_wait_us( usec );
    return 0;
}

uint32_t gpioTick(void) {
    return time_us_32();
}

int gpioInitialise(void) { 
    stdio_init_all();
    usleep(1000* 5000);
    printf("pico booted\n");
    return 0; 
}

typedef struct {
    repeating_timer_t timer;
    gpioTimerFunc_t callback;
    bool fire;
} dsrTimer_t;
static dsrTimer_t dsrTimers[10] = {0,};

static bool repeating_timer_callback(repeating_timer_t *rt) {
    // linux driver style, make calls from a deferred service routine
    // allowing useful work to be performed within the callback
    assert( rt );
    dsrTimer_t *t = rt->user_data;
    t->fire = true;
    return true; // reschedule
}

void deferredTimers(void) {
  for (int i=0; i<sizeof(dsrTimers)/sizeof(dsrTimers[0]); i++) {
    dsrTimer_t *t = &dsrTimers[i];
    if ( t->callback && t->fire ) {
      t->fire = false;
      t->callback();
    }
  }
}

int gpioSetTimerFunc(unsigned id, unsigned millis, gpioTimerFunc_t f) {
    bool success = false;
    assert( id < sizeof(dsrTimers)/sizeof(dsrTimers[0]) );
    dsrTimer_t *dt = &dsrTimers[id];
    repeating_timer_t *t = &(dt->timer);
    // re-arming an active timer used to add a second alarm on the same struct
    cancel_repeating_timer( t );
    dt->fire = false;
    if ( millis ) {
      dt->callback = f;
      success = add_repeating_timer_ms( millis, repeating_timer_callback, dt/*userdata*/, t );
      // no printf here: the flipper alerts call this from interrupt context,
      // and pico stdio can block there for up to a second on its mutex

    } else {
      dt->callback = 0;
      success = true;
    }
    return (success == true)? 0 : 1; // error = 0 == success
}

typedef struct {
    alarm_id_t id;
    uint32_t events;
    uint steady;
    uint gpio;
    int last;               // last level reported
    gpioAlertFunc_t callback;
} glitch_t;
static glitch_t glitches[48] = {0,};   // rp2350b has 48 gpio

#define PICO_GPIO_EVENT_LEVEL_LOW   (1<<0)
#define PICO_GPIO_EVENT_LEVEL_HIGH  (1<<1)
#define PICO_GPIO_EVENT_EDGE_LOW    (1<<2)
#define PICO_GPIO_EVENT_EDGE_HIGH   (1<<3)

int64_t alarm_callback(alarm_id_t id, void *user_data) {
    glitch_t* glitch = user_data;
    glitch->id = 0;
    if ( glitch->callback ) {
        // pigpio alert semantics: level is the new pin state, 0 = low, 1 = high.
        // (this used to pass RISING_EDGE/FALLING_EDGE, which are 0/1 the other
        // way round, so pulled-up switches looked released when pressed.)
        // and like pigpio's glitch filter, only report a change. a bounce that
        // settles back where it was used to be reported again (closed twice).
        int level = gpio_get( glitch->gpio ) ? 1 : 0;
        if ( level != glitch->last ) {
            glitch->last = level;
            glitch->callback( glitch->gpio, level, time_us_32() );
        }
    }
    return 0; //no auto-reschedule
}

void gpio_callback(uint gpio, uint32_t events) {
    glitch_t* glitch = &glitches[gpio];
    glitch->events = events;
    if ( !glitch->callback ) {
        return; // alert disabled (e.g. flippers between games)
    }
    if ( glitch->id > 0 ) {
        cancel_alarm( glitch->id ); // may have just fired, that's fine
        glitch->id = 0;
    }
    // returns 0 when it already fired (steady 0 / time past), -1 on no slots
    alarm_id_t id = add_alarm_in_us( glitch->steady, alarm_callback, glitch/*user_data*/, true/*fire_if_past*/ );
    glitch->id = ( id > 0 ) ? id : 0;
}

int gpioSetAlertFunc(unsigned gpio, gpioAlertFunc_t f) {
    glitch_t* glitch = &glitches[gpio];
    if ( f ) {
        glitch->callback = f;
        glitch->gpio = gpio;
        glitch->last = gpio_get( gpio ) ? 1 : 0;
        gpio_set_irq_enabled_with_callback( gpio, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL, true/*enable*/, &gpio_callback);
    } else {
        // keep gpio and steady: wiping steady here dropped the glitch filter,
        // so the flippers had no debounce from the second game on
        glitch->callback = 0;
        if ( glitch->id > 0 ) {
            cancel_alarm( glitch->id );
            glitch->id = 0;
        }
    }
    return 0;
}

int gpioGlitchFilter(unsigned gpio, unsigned steady) {
    glitch_t* glitch = &glitches[gpio];
    glitch->steady = steady;
    return 0;
}

void* gpioStartThread(gpioThreadFunc_t f, void *userdata) {
    return 0;
}

int gpioSetMode(unsigned gpio, unsigned mode) { 
    gpio_init( gpio );
    gpio_set_dir( gpio, mode );
    return 0; 
}

int gpioWrite(unsigned gpio, unsigned level) {
    gpio_set_function( gpio, GPIO_FUNC_SIO );
    gpio_put( gpio, level );
    return 0; 
}

int gpioRead(unsigned gpio) {
    return gpio_get( gpio );
}

int gpioSetPullUpDown(unsigned gpio, unsigned pud) { 
    switch ( pud ) {
      case PI_PUD_OFF:
        gpio_disable_pulls( gpio ); 
        break;
      case PI_PUD_DOWN:
        gpio_pull_down( gpio );
        break;
      case PI_PUD_UP:
        gpio_pull_up( gpio );
        break;
      default: assert( false );
    }
    return 0; 
}

int gpioPWM(unsigned gpio, unsigned dutycycle) {
    gpio_set_function( gpio, GPIO_FUNC_PWM );
    pwm_set_gpio_level( gpio, dutycycle );
    return 0; 
}

// pigpio style 0..255 duty, so the counter wraps at 255 and the clock divider
// sets the frequency. without a divider it ran at sys clock / 256 (~488 kHz
// at 125 MHz), far too fast for the gpio driven flipper fets.
#define PWM_WRAP 255

int gpioSetPWMfrequency(unsigned gpio, unsigned frequency) {
    uint slice = pwm_gpio_to_slice_num( gpio );
    if ( !frequency ) {
        return -1;
    }
    float div = (float)clock_get_hz( clk_sys ) / ( (float)frequency * (PWM_WRAP + 1) );
    if ( div < 1.0f ) div = 1.0f;
    if ( div > 255.0f ) div = 255.0f; // 8.4 fractional divider max
    pwm_set_clkdiv( slice, div );
    pwm_set_wrap( slice, PWM_WRAP );
    pwm_set_enabled( slice, true );
    return 0;
}

int gpioGetPWMfrequency(unsigned gpio) {
    uint slice = pwm_gpio_to_slice_num( gpio );
    // CSR divider is 8.4 fixed point
    uint32_t div16 = pwm_hw->slice[ slice ].div;
    if ( !div16 ) {
        return 0;
    }
    return (int)( ( (uint64_t)clock_get_hz( clk_sys ) * 16 ) / ( (uint64_t)div16 * (PWM_WRAP + 1) ) );
}

#if defined( ADC_VBUS )
// switched vbus through a 100k / 12k divider, 12 bit adc on a 3.3 V reference.
// not pigpio, the custom board only (see portable.h)
#define VBUS_DIVIDER ( (100.0f + 12.0f) / 12.0f )

float coilSupplyVolts(void) {
    static bool ready = false;
    if ( !ready ) {
        adc_init();
        adc_gpio_init( ADC_VBUS );
        ready = true;
    }
    adc_select_input( ADC_VBUS - ADC_BASE_PIN );
    uint32_t sum = 0;
    for (int i=0; i<8; i++) {
        sum += adc_read();
    }
    return ( sum / 8.0f ) * ( 3.3f / 4096.0f ) * VBUS_DIVIDER;
}
#endif

int gpioCfgClock(unsigned micros, unsigned peripheral, unsigned source) {
    return 0;
}

typedef struct {
    i2c_inst_t *instance;
    uint8_t address;
    uint32_t baud;
} handle_t;

int i2cWriteByteData(unsigned handle, unsigned i2cReg, unsigned bVal) {
    if ( !handle ) {
      return -1;
    }
    uint8_t data[2];
    data[0] = i2cReg;
    data[1] = bVal;
    return i2cWriteDevice( handle, data, sizeof(data) );
}

int i2cWriteDevice(unsigned handle, char *data, unsigned len) {
    if ( !handle || !data || !len ) {
      return -1;
    }
    handle_t *h = (handle_t*)handle;
    i2c_write_blocking( h->instance, h->address, data, len, false/*nostop*/ );
    return 0; 
}

#if defined( PD_SDA )
// used while the coils are armed, so never block on a stuck bus
#define I2C_TIMEOUT_US 3000

int i2cReadI2CBlockData(unsigned handle, unsigned i2cReg, char *buf, unsigned count) {
    if ( !handle || !buf || !count ) {
      return -1;
    }
    handle_t *h = (handle_t*)handle;
    uint8_t reg = i2cReg;
    if ( i2c_write_timeout_us( h->instance, h->address, &reg, 1, true/*nostop*/, I2C_TIMEOUT_US ) != 1 ) {
      return -1;
    }
    int n = i2c_read_timeout_us( h->instance, h->address, (uint8_t*)buf, count, false/*nostop*/, I2C_TIMEOUT_US );
    return ( n == (int)count ) ? n : -1;
}

int i2cWriteI2CBlockData(unsigned handle, unsigned i2cReg, char *buf, unsigned count) {
    uint8_t data[ 33 ]; // register + pigpio's 32 byte limit
    if ( !handle || !buf || !count || count > 32 ) {
      return -1;
    }
    handle_t *h = (handle_t*)handle;
    data[0] = i2cReg;
    memcpy( data + 1, buf, count );
    int n = i2c_write_timeout_us( h->instance, h->address, data, count + 1, false/*nostop*/, I2C_TIMEOUT_US );
    return ( n == (int)count + 1 ) ? 0 : -1;
}
#endif

int i2cOpen(unsigned bus, unsigned address, unsigned flags) { 
    static handle_t handles[4] = {0,};
    static int ix = 0;
    handle_t *h = &handles[ ix ];
    i2c_inst_t *instance;
    uint8_t sda;
    uint8_t scl;
    switch ( bus ) {
      case 0: 
        instance = i2c0; 
        sda = I2C0_SDA;
        scl = I2C0_SCL;
        break;
      case 1: 
        instance = i2c1; 
        sda = I2C1_SDA;
        scl = I2C1_SCL;
        break;
      default: 
        return -1;
    }
    ix++;
    
    h->instance = instance;
    h->address = address;
    h->baud = 400e3;
    i2c_init(	h->instance, h->baud );

    gpio_set_function( sda, GPIO_FUNC_I2C );
    gpio_set_function( scl, GPIO_FUNC_I2C );
    gpio_pull_up( sda );
    gpio_pull_up( scl );
    printf("i2cOpen handle:%p\n",(int)h);
    return (int)h; 
}

