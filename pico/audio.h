#ifndef _PICO_AUDIO_H_
#define _PICO_AUDIO_H_

#include <stdint.h>
#include <stdbool.h>

// i2s out to the speaker bonnet via pio + dma, with a small software mixer.
// mono, played on both channels. clips play in the background
// and the sample buffer must stay valid until it finishes (flash is fine).

#define AUDIO_SAMPLE_RATE  16000  // max98357 supports 8/16/32/44.1/48 khz
#define AUDIO_VOICES       5      // clips that can sound at once (music is one)

void audioInit(void);
// play ima adpcm (see adpcm.h). tag groups related clips: playing a clip
// replaces any clip with the same tag. when all voices are busy the one-shot
// closest to finishing is dropped. loop repeats until stopped.
void audioPlay(int tag, const uint8_t *adpcm, uint32_t count, bool loop);
bool audioPlaying(int tag, const uint8_t *adpcm);
void audioStopTag(int tag);
bool audioBusy(void);
void audioStop(void);

#endif // _PICO_AUDIO_H_
