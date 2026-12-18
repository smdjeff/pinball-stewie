#ifndef _SOUNDS_H_
#define _SOUNDS_H_

#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>

typedef enum {
    sound_boot,
    sound_start,
    sound_launch,
    sound_hit,
    sound_game_over,
    sound_drain,
    sound_brian,
    sound_meg,
    sound_peter,
    sound_lois,
    sound_chris,
    sound_to_go,        // "1 to go" .. "5 to go", see soundCount()
    sound_mode,         // mode announcements, see soundMode()
    sound_prompt,       // "start a mode", repeated while waiting for a shot
    sound_jackpot,
    sound_complete,     // completion music, with the jackpot
    sound_shoot_again,
    sound_idle,         // flipper pressed between games
    // music, played looping with soundMusic()
    sound_music_game,
    sound_music_chris,
    sound_music_peter,
    sound_music_brian,  // old west song, brian's quick draw
    sound_qty
} sound_t;

void soundInit(void);
void soundPlay(sound_t sound);
// "n to go" callout, 1..5
void soundCount(int n);
// announce a mode starting, a gameMode from MODE_PETER on
void soundMode(int m);
// loop a music track under the other sounds. asking for the track that's
// already playing leaves it alone, so it doesn't restart.
void soundMusic(sound_t music);
void soundMusicStop(void);
void soundStopAll(void);

#endif // _SOUNDS_H_
