#ifndef _DISPLAY_H_
#define _DISPLAY_H_

#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>

// 17x7 score display (scroll phat hd), driven from the main loop

typedef enum {
    ANIM_STEWIE,    // stewie looking around, blinking
    ANIM_GUN,       // ray gun firing
    ANIM_GUN2,      // ray gun firing, big flash
    ANIM_RAYGUN,    // ray gun firing the other way
    ANIM_MONKEY,    // evil monkey
    ANIM_QTY
} animId;

void displayInit(void);

// in game: the score stays up. ball shows a rolling ball and the number.
void displayScore(int score);
void displayBall(int ball);

// temporary, then back to the score (or the attract cycle). a score update
// while one is up waits until it finishes.
void displayMessage(const char *text);
void displayAnimation(animId anim, int loops);

// attract cycle: final score, messages and the animations. intro (optional)
// is a message shown first, e.g. at game over.
void displayAttract(const char *intro);

// plain text, stays up
void displayText(char *text);

#endif // _DISPLAY_H_
