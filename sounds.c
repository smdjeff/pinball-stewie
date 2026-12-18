#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#include <limits.h>
#include <assert.h>
#include <signal.h>
//#include "popen_pid.h"
#include "game.h"
#include "portable.h"

#include "sounds.h"

static const char *soundName(sound_t sound) {
  static const char *names[ sound_qty ] = {
    [sound_boot] = "boot", [sound_start] = "start", [sound_launch] = "launch",
    [sound_hit] = "hit", [sound_game_over] = "game_over", [sound_drain] = "drain",
    [sound_brian] = "brian", [sound_meg] = "meg", [sound_peter] = "peter",
    [sound_lois] = "lois", [sound_chris] = "chris", [sound_to_go] = "to_go", [sound_mode] = "mode", [sound_prompt] = "prompt",
    [sound_jackpot] = "jackpot", [sound_complete] = "complete",
    [sound_shoot_again] = "shoot_again", [sound_idle] = "idle",
    [sound_music_game] = "music_game", [sound_music_chris] = "music_chris",
    [sound_music_peter] = "music_peter", [sound_music_brian] = "music_brian",
  };
  return ( sound < sound_qty && names[sound] ) ? names[sound] : "?";
}

#define MUSIC_TAG  sound_qty   // one music voice, separate from the effect groups

#if defined( RASPBERRY_PICO )

#include "pico/audio.h"
#include "pico/sound_clips.h"

// mixed, up to AUDIO_VOICES at once. a new clip replaces one still playing
// from the same group (two hits don't stack), other groups play over each
// other. clips play from flash.

void soundInit(void) {
  printf("soundInit()\n");
  audioInit();
}

static const sound_clip_t *pick(sound_t sound) {
  if ( sound >= sound_qty || !sound_groups[sound].count ) {
    return 0; // no clips built for this one yet
  }
  const sound_group_t *g = &sound_groups[sound];
  return &g->clips[ rand() % g->count ];
}

void soundPlay(sound_t sound) {
  const sound_clip_t *c = pick( sound );
  if ( c ) {
    printf("sound %s: %s\n", soundName(sound), c->name);
    audioPlay( sound, c->adpcm, c->count, false );
  }
}

void soundCount(int n) {
  // the to_go clips are in order, "1 to go" first
  const sound_group_t *g = &sound_groups[ sound_to_go ];
  if ( n < 1 || n > (int)g->count ) {
    return;
  }
  const sound_clip_t *c = &g->clips[ n - 1 ];
  printf("sound to_go: %s\n", c->name);
  audioPlay( sound_to_go, c->adpcm, c->count, false );
}

void soundMode(int m) {
  // the mode clips are in gameMode order, from MODE_PETER (1)
  const sound_group_t *g = &sound_groups[ sound_mode ];
  if ( m < 1 || m > (int)g->count ) {
    return;
  }
  const sound_clip_t *c = &g->clips[ m - 1 ];
  printf("sound mode: %s\n", c->name);
  audioPlay( sound_mode, c->adpcm, c->count, false );
}

void soundMusic(sound_t music) {
  const sound_clip_t *c = pick( music );
  if ( !c ) {
    soundMusicStop();
    return;
  }
  if ( audioPlaying( MUSIC_TAG, c->adpcm ) ) {
    return; // already on, don't restart it
  }
  printf("music %s: %s\n", soundName(music), c->name);
  audioPlay( MUSIC_TAG, c->adpcm, c->count, true );
}

void soundMusicStop(void) {
  audioStopTag( MUSIC_TAG );
}

void soundStopAll(void) {
  audioStop();
}

#else

// desktop: no audio, just say what would play

static sound_t music = sound_qty;

void soundInit(void) {
  printf("soundInit()\n");
}

void soundPlay(sound_t sound) {
  printf("sound %s\n", soundName(sound));
}

void soundCount(int n) {
  printf("sound %d to go\n", n);
}

void soundMode(int m) {
  printf("sound mode %d\n", m);
}

void soundMusic(sound_t m) {
  if ( m != music ) {
    music = m;
    printf("music %s\n", soundName(m));
  }
}

void soundMusicStop(void) {
  if ( music != sound_qty ) {
    music = sound_qty;
    printf("music stop\n");
  }
}

void soundStopAll(void) {
  soundMusicStop();
}

#endif


// typedef struct {
//     int pid;
//     FILE* stream;
//     pthread_t* thread; 
//     const char* file;
//     bool loop;
// } qe_t;
// 
// static qe_t queue[ 6 ] = {0, };
// static bool music_enabled = true;
// 
// static void deQueue( int pid );
// static void enQueue( const char* file, bool loop );
// static bool fullQueue( void );
// 
// static void* startPlayback( void *arg ) {
//    qe_t* e = arg;
//    char *cmd = "aplay";
//    char file[256] = {0,};
//    char *path = getenv( "STEWIE_PATH" );
//    if ( !path ) {
//       path = ".";
//    }
//    snprintf( file, sizeof(file)-1, "%s/sounds/%s.wav", path, e->file );
//    char *args[] = {cmd, "-q", file, NULL};
//    do {
//        printf( "play:%s\n", e->file );
//        e->stream = popen_pid( args, 'w', &(e->pid) );
//        assert( e->stream );
//        assert( e->pid );
//        printf( "waiting:%d\n", e->pid );
//        pclose_pid( e->stream, e->pid ); // waits
//    } while ( e->loop );
//    printf( "done:%d\n", e->pid );
//    memset( e, 0x00, sizeof(qe_t) );
//    return NULL;
// }
// 
// static void deQueue( int pid ) {
//     for (int i=0; i<sizeof(queue)/sizeof(queue[0]); i++) {
//         qe_t* e = &queue[ i ];
//         if ( e->pid == pid ) {
//             memset( e, 0x00, sizeof(qe_t) );
//             return;
//         }
//     }
//     printf("dequeue failed %d\n", pid);
// }
// 
// static void enQueue( const char* file, bool loop ) {
//     for (int i=0; i<sizeof(queue)/sizeof(queue[0]); i++) {
//         qe_t* e = &queue[ i ];
//         if ( e->pid == 0 ) {
//             static int pid = 1;
//             e->pid = pid++;
//             e->file = file;
//             e->loop = loop;
//             e->thread = gpioStartThread( startPlayback, e );
//             return;
//         }
//     }
//     printf("enqueue failed %s\n", file);
// }
// 
// static bool fullQueue( void ) {
//     for (int i=0; i<sizeof(queue)/sizeof(queue[0]); i++) {
//         qe_t* e = &queue[ i ];
//         if ( e->pid == 0 ) {
//             return false;   
//         }
//     }
//     return true;
// }
// 
// void soundInit(void) {
//     printf("soundInit\n");
//     soundStopAll();
// }
// 
// void soundEnableMusic(bool enable) {
//     music_enabled = enable;
// }  
// 
// void soundStopAll(void) {
//     printf("soundStopAll\n");
//     for (int i=0; i<sizeof(queue)/sizeof(queue[0]); i++) {
//         qe_t* e = &queue[ i ];
//         if ( e->pid ) {
//             printf( "killing:%d\n", e->pid );
//             kill( e->pid, SIGINT );
//  //           pclose_pid( e->stream, e->pid );
//  //           gpioStopThread( e->thread );
//         }
//     }
//     memset( queue, 0x00, sizeof(queue) );
// }
// 
// static void soundPlayFile(const char *file, bool loop) {
//     if ( !fullQueue() ) {
//         enQueue( file, loop );
//     }
// }
// 
// void soundPlay(sound_t sound) {
//     switch( sound ) {
//         case sound_boot: {
//             static const char* s = "Small playfield intro";
//             soundPlayFile( s, false );
//             break; }
// 
//         case sound_start: {
//             static const char* s[]= {
//                 "Main theme music",
//                 "Timed event music",
//                 "Chris theme music",
//             };
//             if ( music_enabled ) {
//                 soundPlayFile( s[rand()/(RAND_MAX / 3 + 1)], true );
//             }
//             break; }
// 
//         case sound_launch: {
//             static const char* s[] = {
//                 "Launch 1",
//                 "Launch 2",
//                 "Launch 3",
//                 "Launch 4",
//                 "Launch 5"
//             };
//             soundPlayFile( s[rand()/(RAND_MAX / 5 + 1)], false );
//             break; }
// 
//         case sound_hit: {
//             static const char* s[] = {
//                 "Hit 1",
//                 "Hit 2 (fart)",
//                 "Hit 3",
//                 "Hit 4",
//                 "Hit 5",
//                 "Hit 6",
//                 "Hit 7",
//                 "Hit 8",
//                 "Hit 9",
//                 "Hit 10",
//                 "Hit 11"
//             };
//             soundPlayFile( s[rand()/(RAND_MAX / 10 + 1)], false );
//             break; }
// 
//         case sound_game_over: {
//             static const char* s[]= {
//                 "Stewie says game over man",
//                 "Stewie will not tolerate failure"
//             };
//             soundPlayFile( s[rand()/(RAND_MAX / 2 + 1)], false );
//             break; }
// 
//         case sound_drain: {
//             static const char* s[] = {
//                 "Drain music 1",
//                 "Drain music 2",
//                 "Drain music 3",
//                 "Drain music 4",
//                 "Drain music 5",
//             };
//             soundPlayFile( s[rand()/(RAND_MAX / 5 + 1)], false );
//             break; }
// 
//         case sound_brian: {
//             static const char* s[]= {
//                 "Brian asks if anyone wants a mojito",
//                 "Brian says good good so far",
//                 "Brian says wow",
//             };
//             soundPlayFile( s[rand()/(RAND_MAX / 3 + 1)], false );
//             break; }
// 
//         case sound_meg: {
//             static const char* s[]= {
//                 "Meg cries",
//                 "Meg hates everyone",
//                 "Meg wants Lois to do something"
//             };
//             soundPlayFile( s[rand()/(RAND_MAX / 3 + 1)], false );
//             break; }
// 
//         case sound_peter: {
//             static const char* s[]= {
//                 "Peter giggles",
//                 "Peter has an idea",
//                 "Peter says that was awesome",
//                 "Peter says you bastard"
//             };
//             soundPlayFile( s[rand()/(RAND_MAX / 4 + 1)], false );
//             break; }
// 
//         case sound_lois: {
//             static const char* s[]= {
//                 "Lois advises Meg",
//                 "Lois isn't wearing any panties",
//                 "Lois says what on earth was that"
//             };
//             soundPlayFile( s[rand()/(RAND_MAX / 3 + 1)], false );
//             break; }
// 
//         case sound_chris: {
//             static const char* s[]= {
//                 "Chris isn't supposed to mention poo",
//                 "Someone peed in Chris' pants"
//             };
//             soundPlayFile( s[rand()/(RAND_MAX / 2 + 1)], false );
//             break; }
//     }
// }
// 
