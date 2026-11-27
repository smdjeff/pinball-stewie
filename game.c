#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "portable.h"

#include "stewie-lamps.h"
#include "flippers.h"
#include "switches.h"
#include "lamps.h"
#include "display.h"
#include "sounds.h"
#include "timers.h"

#include "game.h"

// game flow ported from cabin fever (tweenpin.c): startGame / nextBall /
// gameOver, a GAME_TMR state machine for loading and launching the ball with
// retries, and named timers for everything else. all of it runs from the
// main loop.

#define SCORE_HIT            10
#define SCORE_COLUMN        100
#define SCORE_ALL_FAMILY    500
#define SCORE_ALL_LAMPS    1000

#define PETER_SECONDS        30
#define CHRIS_COLUMN_MS    5000
#define START_CYCLE_MS      400
#define LOOP_TIMEOUT_MS    1000   // both loop optos must trip within this
#define SHOOTER_PULSE_MS    100
#define AUTO_PLUNGE_MS     1000
#define IDLE_QUIET_MS     60000   // flipper between games: talk if none this long

static bool gameIsOn = false;
static uint8_t ballInPlay = 0;
static uint32_t score = 0;
static bool ballIsLoading = false;   // ball is in (or being launched from) the shooter lane
static uint8_t launchRetries = 0;
static gameMode mode = MODE_START;

//////////////////////////////////////////////////////////////////////////
// shots and their lamp columns

typedef enum { SHOT_LOIS, SHOT_MEG, SHOT_PETER, SHOT_CHRIS, SHOT_BRIAN, SHOT_QTY } shot_t;

typedef struct {
    const char *name;
    int lamps;                  // lamps in the column
    void (*draw)(int value);    // ledMatrixXxx()
    sound_t sound;
    blinks_t blink;
    gameMode mode;              // mode this shot picks in start mode
} shotInfo_t;

static const shotInfo_t shots[ SHOT_QTY ] = {
    { "lois",  4, ledMatrixLois,  sound_lois,  blink_lois,  MODE_LOIS  },
    { "meg",   3, ledMatrixMeg,   sound_meg,   blink_meg,   MODE_MEG   },
    { "peter", 5, ledMatrixPeter, sound_peter, blink_peter, MODE_PETER },
    { "chris", 5, ledMatrixChris, sound_chris, blink_chris, MODE_CHRIS },
    { "brian", 5, ledMatrixBrian, sound_brian, blink_brian, MODE_BRIAN },
};

static int lit[ SHOT_QTY ];   // lamps lit per column (bitmask)
static int chrisColumn = 0;   // chris mode: the lit column

static int fullColumn(shot_t s) {
    return (1 << shots[s].lamps) - 1;
}

static void drawColumns(void) {
    for (int s=0; s<SHOT_QTY; s++) {
        shots[s].draw( lit[s] );
    }
}

static void clearColumns(void) {
    memset( lit, 0x00, sizeof(lit) );
    ledMatrixClear();
}

static int columnsToGo(void) {
    int n = 0;
    for (int s=0; s<SHOT_QTY; s++) {
        if ( lit[s] != fullColumn(s) ) n++;
    }
    return n;
}

static bool allColumnsFull(void) {
    for (int s=0; s<SHOT_QTY; s++) {
        if ( lit[s] != fullColumn(s) ) return false;
    }
    return true;
}

//////////////////////////////////////////////////////////////////////////
// score

static void increaseScore(uint32_t value) {
    score += value;
    if ( !ballIsLoading ) {
        displayScore( score );
    }
}

//////////////////////////////////////////////////////////////////////////
// shooter / ball handling

static void shooterTimer(timerEvent id, uint16_t data) {
    cancelTimer( SHOOTER_TMR );
    gpioWrite( SOLENOID_SHOOTER, 0 );
}

static void launch(void) {
    if ( switchClosed( SWITCH_SHOOTER ) ) {
        printf("launch\n");
        soundPlay( sound_launch );
        gpioWrite( SOLENOID_SHOOTER, 1 );
        setTimer( SHOOTER_TMR, SHOOTER_PULSE_MS, 0 );
    }
    setTimer( GAME_TMR, TWO_SECONDS, GAME_BALL_CHECK );
}

static void gameTimer(timerEvent id, uint16_t state) {
    if ( !gameIsOn ) {
        cancelTimer( GAME_TMR );
        return;
    }

    switch ( state ) {
        case GAME_BALL_LOAD:
            // wait in the shooter lane for the start button
            cancelTimer( GAME_TMR );
            ballIsLoading = true;
            launchRetries = 0;
            printf("ball %d\n", ballInPlay);
            displayBall( ballInPlay );
            break;

        case GAME_BALL_CHECK:
            // from cabin fever: if the shooter switch is still closed the kick
            // didn't move the ball (or it rolled back). retry a few times only,
            // so a stuck switch doesn't fire the shooter all game.
            cancelTimer( GAME_TMR );
            if ( switchClosed( SWITCH_SHOOTER ) ) {
                if ( launchRetries < LAUNCH_RETRIES ) {
                    launchRetries++;
                    printf("launch retry %d\n", launchRetries);
                    launch();
                } else {
                    // give up, back to waiting for the start button
                    setTimer( GAME_TMR, 10, GAME_BALL_LOAD );
                }
            } else {
                launchRetries = 0;
                setTimer( GAME_TMR, 10, GAME_SCORE );
            }
            break;

        case GAME_BALL_AGAIN:
            ballIsLoading = true;
            launchRetries = 0;
            lampsBlink( blink_shoot_again );
            setTimer( GAME_TMR, AUTO_PLUNGE_MS, GAME_BALL_AGAIN_1 );
            break;

        case GAME_BALL_AGAIN_1:
            lampsBlink( blink_none );
            launch();
            break;

        case GAME_SCORE:
            // one shot, so it doesn't keep redrawing over other messages
            cancelTimer( GAME_TMR );
            ballIsLoading = false;
            displayScore( score );
            break;

        case GAME_BALL_WAIT:
        default:
            cancelTimer( GAME_TMR );
            break;
    }
}

//////////////////////////////////////////////////////////////////////////
// modes

static const char* modeName(gameMode m) {
    switch ( m ) {
        case MODE_START: return "start";
        case MODE_PETER: return "peter";
        case MODE_MEG:   return "meg";
        case MODE_LOIS:  return "lois";
        case MODE_CHRIS: return "chris";
        case MODE_BRIAN: return "brian";
        default: return "?";
    }
}

static void modeBegin(gameMode m) {
    printf("mode %s\n", modeName(m));
    mode = m;
    cancelTimer( MODE_TMR );
    clearColumns();

    static const char *titles[] = {
        [MODE_PETER] = "Peter", [MODE_MEG] = "Meg",     [MODE_LOIS] = "Lois",
        [MODE_CHRIS] = "Chris", [MODE_BRIAN] = "Brian",
    };
    if ( mode != MODE_START && titles[mode] ) {
        displayMessage( titles[mode] );
    }

    // chris has his theme, peter's 30 s timer gets the timed event music,
    // everything else the main theme
    soundMusic( mode == MODE_CHRIS ? sound_music_chris :
                mode == MODE_PETER ? sound_music_peter : sound_music_game );

    switch ( mode ) {
        case MODE_START:
            setTimer( MODE_TMR, START_CYCLE_MS, 0 );
            break;
        case MODE_PETER:
            setTimer( MODE_TMR, ONE_SECOND, PETER_SECONDS );
            break;
        case MODE_CHRIS:
            chrisColumn = rand() % SHOT_QTY;
            lit[ chrisColumn ] = fullColumn( chrisColumn );
            drawColumns();
            setTimer( MODE_TMR, CHRIS_COLUMN_MS, 0 );
            break;
        default:
            break;
    }
}

static void modeTimer(timerEvent id, uint16_t data) {
    switch ( mode ) {
        case MODE_START:
            // light each column in turn
            ledMatrixClear();
            shots[ data % SHOT_QTY ].draw( fullColumn( data % SHOT_QTY ) );
            setTimer( MODE_TMR, START_CYCLE_MS, data + 1 );
            break;

        case MODE_PETER:
            if ( data > 1 ) {
                setTimer( MODE_TMR, ONE_SECOND, data - 1 );
            } else {
                printf("peter timer expired\n");
                modeBegin( MODE_START ); // ball stays in play
            }
            break;

        case MODE_CHRIS: {
            // not hit in time, move the lit column
            clearColumns();
            chrisColumn = rand() % SHOT_QTY;
            lit[ chrisColumn ] = fullColumn( chrisColumn );
            drawColumns();
            break; }

        default:
            cancelTimer( MODE_TMR );
            break;
    }
}

// regular play: each hit lights the next lamp in the column, a full column
// scores a bonus and blinks. returns true when this hit filled the column.
// the character speaks unless the caller has its own callout.
static bool regularShot(shot_t s, bool speak) {
    bool filled = false;
    if ( lit[s] == fullColumn(s) ) {
        increaseScore( SCORE_HIT ); // already full
    } else {
        lit[s] = (lit[s] << 1) | 0x01;
        if ( lit[s] >= fullColumn(s) ) {
            lit[s] = fullColumn(s);
            filled = true;
            if ( speak ) soundPlay( shots[s].sound );
            increaseScore( SCORE_COLUMN );
        } else {
            increaseScore( SCORE_HIT );
        }
    }
    drawColumns();
    return filled;
}

// a column (peter) or family member (meg) done: "n to go", or the jackpot
static void callout(void) {
    int n = columnsToGo();
    if ( n ) {
        soundCount( n );
    } else {
        soundPlay( sound_jackpot );
        soundPlay( sound_complete );
    }
}

static void shot(shot_t s) {
    printf("shot %s (%s mode)\n", shots[s].name, modeName(mode));
    soundPlay( sound_hit );

    switch ( mode ) {
        case MODE_START:
            increaseScore( SCORE_HIT );
            soundPlay( shots[s].sound );
            modeBegin( shots[s].mode );
            break;

        case MODE_PETER:
            if ( regularShot( s, false ) ) {
                callout();
            }
            if ( allColumnsFull() ) {
                printf("peter: all lamps\n");
                displayAnimation( ANIM_STEWIE, 1 );
                increaseScore( SCORE_ALL_LAMPS );
                clearColumns();
                lampsBlink( shots[s].blink );
            }
            break;

        case MODE_MEG:
            if ( lit[s] != fullColumn(s) ) {
                lit[s] = fullColumn(s);
                callout();
                increaseScore( SCORE_COLUMN );
                drawColumns();
                if ( allColumnsFull() ) {
                    printf("meg: whole family\n");
                    displayAnimation( ANIM_MONKEY, 1 );
                    increaseScore( SCORE_ALL_FAMILY );
                    clearColumns();
                    lampsBlink( shots[s].blink );
                }
            } else {
                increaseScore( SCORE_HIT );
            }
            break;

        case MODE_CHRIS:
            if ( s == chrisColumn ) {
                displayAnimation( ANIM_GUN, 1 );
                soundPlay( shots[s].sound );
                increaseScore( SCORE_COLUMN * 2 );
                modeTimer( MODE_TMR, 0 );               // pick a new column now
                setTimer( MODE_TMR, CHRIS_COLUMN_MS, 0 );
            } else {
                increaseScore( SCORE_HIT );
            }
            break;

        case MODE_LOIS:   // TODO flipper energy
        case MODE_BRIAN:  // TODO quick draw
        default:
            regularShot( s, true );
            if ( lit[s] == fullColumn(s) ) {
                lit[s] = 0;
                lampsBlink( shots[s].blink );
            }
            break;
    }
}

//////////////////////////////////////////////////////////////////////////
// brian / chris loop: two optos, the order they trip gives the direction

static bool loopBrianChris = false;   // brian_chris opto tripped first
static bool loopChrisBrian = false;   // chris_brian opto tripped first

static void loopTimer(timerEvent id, uint16_t data) {
    // only one opto tripped, ball didn't make the loop
    cancelTimer( LOOP_TMR );
    loopBrianChris = false;
    loopChrisBrian = false;
}

static void loopSwitch(int gpio) {
    if ( gpio == SWITCH_BRIAN_CHRIS ) {
        if ( loopChrisBrian ) {
            loopTimer( LOOP_TMR, 0 );
            shot( SHOT_CHRIS );
        } else {
            loopBrianChris = true;
            setTimer( LOOP_TMR, LOOP_TIMEOUT_MS, 0 );
        }
    } else {
        if ( loopBrianChris ) {
            loopTimer( LOOP_TMR, 0 );
            shot( SHOT_BRIAN );
        } else {
            loopChrisBrian = true;
            setTimer( LOOP_TMR, LOOP_TIMEOUT_MS, 0 );
        }
    }
}

//////////////////////////////////////////////////////////////////////////
// attract

static void attractTimer(timerEvent id, uint16_t data) {
    static int st = 0;
    static uint32_t ct = 1;

    switch ( st ) {
        case 0:
            ledMatrixBrian( ct & 0x1f );
            ledMatrixMeg( (ct>>5) & 0x07 );
            ledMatrixPeter( (ct>>8) &0x1f  );
            ledMatrixLois( (ct>>13) & 0x0f );
            ledMatrixChris( (ct>>17) & 0x1f );
            ct <<= 1;
            if ( ct > 0x7FFFFF ) {
                ledMatrixClear();
                ct = 1;
                st++;
            }
            break;
        case 1:
            ledMatrixBrian( ct & 0x1f );
            ledMatrixMeg( ct & 0x07 );
            ledMatrixPeter( ct & 0x1f );
            ledMatrixLois( ct & 0x0f );
            ledMatrixChris( ct & 0x1f );
            ct <<= 1;
            if ( ct > 0x3f ) {
                ledMatrixClear();
                ct = 1;
                st++;
            }
            break;
        case 2:
            switch( ct ) {
                case 1: ledMatrixClear(); ledMatrixBrian( 0x1f ); ct++; break;
                case 2: ledMatrixClear(); ledMatrixMeg( 0x07 ); ct++; break;
                case 3: ledMatrixClear(); ledMatrixPeter( 0x1f ); ct++; break;
                case 4: ledMatrixClear(); ledMatrixLois( 0x0f ); ct++; break;
                case 5: ledMatrixClear(); ledMatrixChris( 0x1f ); ct++; break;
                case 6: ledMatrixClear(); ledMatrixLois( 0x0f ); ct++; break;
                case 7: ledMatrixClear(); ledMatrixPeter( 0x1f ); ct++; break;
                case 8: ledMatrixClear(); ledMatrixMeg( 0x07 ); ct++; break;
                case 9: ledMatrixClear(); ledMatrixBrian( 0x1f ); ct++; break;
                case 10: ledMatrixBrian( 0x1f ); ledMatrixMeg( 0x07 ); ledMatrixPeter( 0x1f ); ledMatrixLois( 0x0f ); ledMatrixChris( 0x1f ); ct++; break;
                case 11: ledMatrixClear(); ct++; break;
                case 12: ledMatrixBrian( 0x1f ); ledMatrixMeg( 0x07 ); ledMatrixPeter( 0x1f ); ledMatrixLois( 0x0f ); ledMatrixChris( 0x1f ); ct++; break;
                default: ledMatrixClear(); ct = 1; st++; break;
            }
            break;
        default:
            st = 0;
            break;
    }
}

static void attractStart(void) {
    ledMatrixClear();
    setTimer( ATTRACT_TMR, 80, 0 );
}

//////////////////////////////////////////////////////////////////////////
// game flow

static void nextBall(bool drained) {
    lampsBlink( blink_none );
    if ( ballInPlay < BALLS_PER_GAME ) {
        ballInPlay++;
        if ( drained ) {
            soundPlay( sound_drain );
        }
        modeBegin( MODE_START );
        gameTimer( GAME_TMR, GAME_BALL_LOAD );
    } else {
        printf("game over, score %u\n", (unsigned)score);
        soundPlay( sound_game_over );
        gameStop();
    }
}

static void drain(void) {
    printf("drain (%s mode)\n", modeName(mode));
    if ( mode == MODE_PETER ) {
        // peter mode: drains auto plunge, the ball isn't lost
        soundPlay( sound_shoot_again );
        setTimer( GAME_TMR, 10, GAME_BALL_AGAIN );
    } else {
        // every other mode ends when the ball drains
        nextBall( true );
    }
}

// like cabin fever: between games a flipper press gets a random line, unless
// the buttons were pressed in the last minute (so mashing them stays quiet)
static uint32_t lastFlipper = 0;

static void idleFlipper(void) {
    uint32_t now = getSysTime();
    static bool pressed = false;
    if ( !pressed || (uint32_t)(now - lastFlipper) >= IDLE_QUIET_MS ) {
        soundPlay( sound_idle );
    }
    pressed = true;
    lastFlipper = now;
}

void gameSwitch(int gpio, bool closed) {
    if ( !gameIsOn ) {
        if ( ( gpio == SWITCH_FLIPPER_LEFT || gpio == SWITCH_FLIPPER_RIGHT ) && closed ) {
            idleFlipper();
            return;
        }
        if ( gpio == SWITCH_START && closed ) {
            gameStart();
            launch(); // the start press also launches the first ball
        }
        return;
    }

    switch ( gpio ) {
        case SWITCH_START:
            // launch from the shooter lane, unless a launch is already underway
            if ( closed && ballIsLoading && !isActiveTimer( GAME_TMR ) ) {
                launch();
            }
            break;

        case SWITCH_SHOOTER:
            if ( closed && !ballIsLoading ) {
                drain();
            }
            break;

        case SWITCH_LOIS:  if ( closed ) shot( SHOT_LOIS );  break;
        case SWITCH_MEG:   if ( closed ) shot( SHOT_MEG );   break;
        case SWITCH_PETER: if ( closed ) shot( SHOT_PETER ); break;

        case SWITCH_BRIAN_CHRIS:
        case SWITCH_CHRIS_BRIAN:
            if ( closed ) loopSwitch( gpio );
            break;
    }
}

void gameStart(void) {
    if ( gameIsOn ) {
        return;
    }
    printf("game start\n");
    srand( gpioTick() ); // time(0) doesn't tick on the pico, button timing does
    gameIsOn = true;
    score = 0;
    ballInPlay = 0;
    cancelTimer( ATTRACT_TMR );
    ledMatrixClear();
    soundPlay( sound_start );
    flippersEnable( true );
    gpioWrite( LAMP_PLAYFIELD, LAMP_ON );
    nextBall( false );
}

void gameStop(void) {
    if ( !gameIsOn ) {
        return;
    }
    gameIsOn = false;
    ballIsLoading = false;
    cancelTimer( GAME_TMR );
    cancelTimer( MODE_TMR );
    cancelTimer( LOOP_TMR );
    shooterTimer( SHOOTER_TMR, 0 );
    lampsBlink( blink_none );
    gpioWrite( LAMP_PLAYFIELD, LAMP_OFF );
    flippersEnable( false );
    lastFlipper = getSysTime(); // they were flipping all game, stay quiet a minute
    soundMusicStop();
    displayAttract( "Damn" ); // then the final score, messages and animations
    attractStart();
}

bool gameOn(void) {
    return gameIsOn;
}

void gameInit(void) {
    initTimer( ATTRACT_TMR, attractTimer );
    initTimer( GAME_TMR,    gameTimer );
    initTimer( MODE_TMR,    modeTimer );
    initTimer( LOOP_TMR,    loopTimer );
    initTimer( SHOOTER_TMR, shooterTimer );

    gpioSetMode( SOLENOID_SHOOTER, PI_OUTPUT );
    gpioWrite( SOLENOID_SHOOTER, 0 );

    soundPlay( sound_boot );
    displayAttract( NULL );
    attractStart();
}
