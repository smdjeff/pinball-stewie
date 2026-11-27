#ifndef _ADPCM_H_
#define _ADPCM_H_

#include <stdint.h>

// ima adpcm decoder, the counterpart of adpcm_encode() in tools/mksounds.py.
// plain c (no pico sdk) so it can be checked on the desktop.

typedef struct {
    int32_t pred;
    int32_t index;
} adpcm_state_t;

static const int16_t adpcm_steps[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41,
    45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209,
    230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876,
    963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749,
    3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630,
    9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385,
    24623, 27086, 29794, 32767,
};
static const int8_t adpcm_index[8] = { -1, -1, -1, -1, 2, 4, 6, 8 };

static inline int16_t adpcmDecode(adpcm_state_t *st, uint8_t code) {
    int32_t step = adpcm_steps[ st->index ];
    int32_t delta = step >> 3;
    if ( code & 4 ) delta += step;
    if ( code & 2 ) delta += step >> 1;
    if ( code & 1 ) delta += step >> 2;
    st->pred += ( code & 8 ) ? -delta : delta;
    if ( st->pred > 32767 ) st->pred = 32767;
    if ( st->pred < -32768 ) st->pred = -32768;
    st->index += adpcm_index[ code & 7 ];
    if ( st->index < 0 ) st->index = 0;
    if ( st->index > 88 ) st->index = 88;
    return (int16_t)st->pred;
}

// sample i of a clip, low nibble first
static inline uint8_t adpcmNibble(const uint8_t *data, uint32_t i) {
    uint8_t b = data[ i >> 1 ];
    return ( i & 1 ) ? ( b >> 4 ) : ( b & 0x0f );
}

#endif // _ADPCM_H_
