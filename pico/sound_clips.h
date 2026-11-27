#ifndef _SOUND_CLIPS_H_
#define _SOUND_CLIPS_H_

#include <stdint.h>
#include "../sounds.h"

// clips built into flash by tools/mksounds.py (see CMakeLists.txt), as
// ima adpcm: 4 bits per sample, low nibble first, decoder starts from 0/0

typedef struct {
    const uint8_t *adpcm;
    uint32_t count;     // samples
    const char *name;
} sound_clip_t;

typedef struct {
    const sound_clip_t *clips;
    uint32_t count;     // 0 when the group has no clips
} sound_group_t;

extern const sound_group_t sound_groups[ sound_qty ];

#endif // _SOUND_CLIPS_H_
