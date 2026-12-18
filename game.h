#ifndef _GAME_H_
#define _GAME_H_

#include <stdint.h>
#include <stdbool.h>

void gameInit(void);
void gameStart(void);
void gameStop(void);
bool gameOn(void);

// a playfield switch changed, called from the main loop by switchesDrive()
void gameSwitch(int gpio, bool closed);

#define BALLS_PER_GAME   5
#define LAUNCH_RETRIES   3

// ball handling states for GAME_TMR (after cabin fever's gameStates)
typedef enum {
    GAME_BALL_WAIT,      // nothing pending
    GAME_BALL_LOAD,      // ball N is in the shooter lane, wait for start button
    GAME_BALL_CHECK,     // after a launch, did the ball leave the shooter lane?
    GAME_BALL_AGAIN,     // auto plunge (shoot again), lamp blinks first
    GAME_BALL_AGAIN_1,   // auto plunge, fire
    GAME_SCORE           // ball in play, show the score
} gameStates;

// play modes, see README "Game operation"
typedef enum {
    MODE_START,          // shots lit in sequence, the shot hit picks the mode
    MODE_PETER,          // 30 s to light all 22 lamps, drains auto plunge
    MODE_MEG,            // hit each family member once, ends at drain
    MODE_LOIS,           // flipper energy: each shot weakens the flippers, ends at zero
    MODE_CHRIS,          // shoot the lit (random) column for double points
    MODE_BRIAN,          // quick draw: shoot the flashed column within 5 s of "draw"
} gameMode;

#endif // _GAME_H_
