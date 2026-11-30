#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <signal.h>
#include <sys/time.h>
#include <assert.h>
#include <unistd.h>
#include <time.h>
#include "portable.h"

#include "stewie-lamps.h"
#include "flippers.h"
#include "switches.h"
#include "lamps.h"
#include "display.h"
#include "sounds.h" 
#include "game.h"
#include "timers.h"
    

volatile bool killed = false;
static void intHandler(int sig) {
    printf("intHandler:%d\n",sig);
//    signal(sig, SIG_IGN);
    killed = true;
}


int main(int argc, char *argv[]) {

    // https://github.com/joan2937/pigpio/issues/399
    gpioCfgClock( 5, 0, 0 ); // tell gpio to use PWM peripheral

    gpioInitialise();

    // TODO custom board (hardware/stewie-board): USB-C PD before any coil.
    // The STUSB4500 negotiates on its own from its NVM, and its factory
    // defaults don't ask for 20 V at the current the coils need. At boot:
    //   1. read the STUSB4500 NVM over I2C (SCL GPIO37, SDA GPIO36)
    //   2. if the sink PDOs aren't 20 V / 5 A with a 5 V fallback, program
    //      them and trigger a renegotiation (soft reset)
    //   3. wait for POWER_OK3 (GPIO32) and read back the negotiated contract
    //   4. only then raise the coil enable (GPIO34); on a 5 V or 15 V contract
    //      run lamps, display and sound but keep the coils off
    // Needs a 5 A e-marked cable for 20 V / 5 A. Notes: docs/custom-board.md.
#if defined( COIL_ENABLE )
    gpioSetMode( COIL_ENABLE, PI_OUTPUT );
    gpioWrite( COIL_ENABLE, 0 );   // coils disarmed until the pd check exists
#endif
    ledMatrixInit();
    flippersInit();
    switchesInit();
    lampsInit();
    displayInit();
    soundInit();
    gameInit();

    // unsigned int seed;
    // getrandom( &seed, sizeof(seed), 0 );
    srand( time(0) );

    //// run
    signal(SIGINT, intHandler);
    // like cabin fever, only time critical work (flippers, debounce, lamp
    // matrix refresh) happens in timer/interrupt context. game logic runs here.
    while ( !killed ) {
        usleep(1);
        deferredTimers();   // portable.h hardware timer callbacks
        switchesDrive();    // queued playfield switch changes -> game
        driveTimers();      // game event timers
        fflush(stdout);
    }

    //// stop
    printf("killing...\n");
    gameStop();
    for (int i=0;i<10;i++ ) {
       gpioCancelTimer( i );
    }
    ledMatrixClear();
    printf("killed\n");
    
    return 0;
}

