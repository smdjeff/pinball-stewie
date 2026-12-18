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
#if defined( COIL_ENABLE )
#include "pd.h"
#endif
    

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

#if defined( COIL_ENABLE )
    pdInit();   // custom board: usb-c pd, arms the coils once there's 20 V
#endif
    ledMatrixInit();
    flippersInit();
    switchesInit();
    lampsInit();
    displayInit();
    soundInit();
    gameInit();
#if defined( COIL_ENABLE )
    // the charger is on the usb port, so the display is the only way to tell
    if ( !pdCoilsArmed() ) {
        displayMessage( "No 20V" );
    }
#endif

    // unsigned int seed;
    // getrandom( &seed, sizeof(seed), 0 );
    srand( time(0) );

    //// run
    signal(SIGINT, intHandler);
    // like cabin fever, only time critical work (flippers, debounce, lamp
    // matrix refresh) happens in timer/interrupt context. game logic runs here.
    while ( !killed ) {
        usleep(1);
#if defined( COIL_ENABLE )
        pdDrive();          // drops the coil enable if the 20 V goes away
#endif
        deferredTimers();   // portable.h hardware timer callbacks
        switchesDrive();    // queued playfield switch changes -> game
        driveTimers();      // game event timers
        fflush(stdout);
    }

    //// stop
    printf("killing...\n");
#if defined( COIL_ENABLE )
    pdStop();
#endif
    gameStop();
    for (int i=0;i<10;i++ ) {
       gpioCancelTimer( i );
    }
    ledMatrixClear();
    printf("killed\n");
    
    return 0;
}

