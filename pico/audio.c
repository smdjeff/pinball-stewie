#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "hardware/clocks.h"

#include "../portable.h"
#include "audio.h"
#include "adpcm.h"
#include "i2s.pio.h"

static PIO pio = pio0;
static int sm = -1;

// two dma channels chained in a ping pong over two ram buffers. the pio is
// fed nonstop (silence when nothing plays); each time a buffer finishes
// its irq mixes the voices into it while the other one plays.
// 128 samples is 8 ms at 16 khz, so a new sound starts within ~16 ms.
#define BUF_SAMPLES 128
static int16_t buf[2][ BUF_SAMPLES ];
static int dma[2] = { -1, -1 };

typedef struct {
    const uint8_t *data;    // adpcm
    uint32_t count;         // samples in the clip
    uint32_t pos;           // next sample, pos == count is done
    adpcm_state_t st;
    bool loop;
    int tag;
} voice_t;
static voice_t voices[ AUDIO_VOICES ];

static inline bool playing(const voice_t *v) {
    return v->data && v->pos < v->count;
}

static void mix(int16_t *out) {
    int32_t acc[ BUF_SAMPLES ] = {0,};
    for (int n=0; n<AUDIO_VOICES; n++) {
        voice_t *v = &voices[n];
        for (int i=0; i<BUF_SAMPLES && playing(v); i++) {
            acc[i] += adpcmDecode( &v->st, adpcmNibble( v->data, v->pos ) );
            if ( ++v->pos >= v->count && v->loop ) {
                v->pos = 0;                         // the encoder starts from 0/0 too
                v->st = (adpcm_state_t){ 0, 0 };
            }
        }
    }
    for (int i=0; i<BUF_SAMPLES; i++) {
        int32_t s = acc[i];
        if ( s > 32767 ) s = 32767;
        if ( s < -32768 ) s = -32768;
        out[i] = (int16_t)s;
    }
}

static void __isr dmaHandler(void) {
    for (int i=0; i<2; i++) {
        if ( dma_channel_get_irq0_status( dma[i] ) ) {
            dma_channel_acknowledge_irq0( dma[i] );
            // channel i just finished buf[i] and chained to the other one.
            // refill it and rewind it; the count reloads on the next trigger.
            mix( buf[i] );
            dma_channel_set_read_addr( dma[i], buf[i], false );
        }
    }
}

static void pioInit(void) {
    sm = pio_claim_unused_sm( pio, true );
    uint offset = pio_add_program( pio, &i2s_split_program );

    pio_sm_config c = i2s_split_program_get_default_config( offset );
    sm_config_set_out_pins( &c, AUDIO_I2S_DIN, 1 );
    sm_config_set_set_pins( &c, AUDIO_I2S_LRCLK, 1 );
    sm_config_set_sideset_pins( &c, AUDIO_I2S_BCLK );
    sm_config_set_out_shift( &c, false/*msb first*/, true/*autopull*/, 32 );
    sm_config_set_fifo_join( &c, PIO_FIFO_JOIN_TX );
    // 2 channels x 16 bits x 4 cycles per bit
    float div = (float)clock_get_hz( clk_sys ) / ( AUDIO_SAMPLE_RATE * 32 * 4 );
    sm_config_set_clkdiv( &c, div );

    pio_gpio_init( pio, AUDIO_I2S_DIN );
    pio_gpio_init( pio, AUDIO_I2S_LRCLK );
    pio_gpio_init( pio, AUDIO_I2S_BCLK );
    pio_sm_set_consecutive_pindirs( pio, sm, AUDIO_I2S_DIN, 1, true );
    pio_sm_set_consecutive_pindirs( pio, sm, AUDIO_I2S_LRCLK, 1, true );
    pio_sm_set_consecutive_pindirs( pio, sm, AUDIO_I2S_BCLK, 1, true );

    pio_sm_init( pio, sm, offset + i2s_split_offset_entry_point, &c );
    pio_sm_exec( pio, sm, pio_encode_set( pio_y, 14 ) ); // bits per channel - 2
    pio_sm_set_enabled( pio, sm, true );
}

void audioInit(void) {
    printf("audioInit\n");
    memset( voices, 0x00, sizeof(voices) );
    memset( buf, 0x00, sizeof(buf) );
    pioInit();

    dma[0] = dma_claim_unused_channel( true );
    dma[1] = dma_claim_unused_channel( true );
    for (int i=0; i<2; i++) {
        dma_channel_config d = dma_channel_get_default_config( dma[i] );
        // 16 bit writes are replicated into both halves of the fifo word,
        // so each mono sample goes out as left and right
        channel_config_set_transfer_data_size( &d, DMA_SIZE_16 );
        channel_config_set_read_increment( &d, true );
        channel_config_set_write_increment( &d, false );
        channel_config_set_dreq( &d, pio_get_dreq( pio, sm, true ) );
        channel_config_set_chain_to( &d, dma[ !i ] );
        dma_channel_configure( dma[i], &d, &pio->txf[sm], buf[i], BUF_SAMPLES, false );
        dma_channel_set_irq0_enabled( dma[i], true );
    }
    irq_set_exclusive_handler( DMA_IRQ_0, dmaHandler );
    irq_set_enabled( DMA_IRQ_0, true );
    dma_channel_start( dma[0] );

#if defined( AUDIO_SD )
    // custom board: the amps' SD_MODE. low (the pin's reset state) keeps them
    // off through boot; turn them on once the i2s clocks are running
    gpio_init( AUDIO_SD );
    gpio_set_dir( AUDIO_SD, GPIO_OUT );
    gpio_put( AUDIO_SD, 1 );
#endif
}

void audioPlay(int tag, const uint8_t *adpcm, uint32_t count, bool loop) {
    if ( !adpcm || !count ) {
        return;
    }
    uint32_t irqs = save_and_disable_interrupts();
    voice_t *use = 0;
    for (int n=0; n<AUDIO_VOICES && !use; n++) {
        if ( playing(&voices[n]) && voices[n].tag == tag ) use = &voices[n];
    }
    for (int n=0; n<AUDIO_VOICES && !use; n++) {
        if ( !playing(&voices[n]) ) use = &voices[n];
    }
    if ( !use ) {
        // all busy: drop the one-shot closest to its end, never a loop
        for (int n=0; n<AUDIO_VOICES; n++) {
            voice_t *v = &voices[n];
            if ( v->loop ) continue;
            if ( !use || ( v->count - v->pos ) < ( use->count - use->pos ) ) use = v;
        }
    }
    if ( use ) {
        use->data = adpcm;
        use->count = count;
        use->pos = 0;
        use->st = (adpcm_state_t){ 0, 0 };
        use->loop = loop;
        use->tag = tag;
    }
    restore_interrupts( irqs );
}

bool audioPlaying(int tag, const uint8_t *adpcm) {
    for (int n=0; n<AUDIO_VOICES; n++) {
        if ( playing(&voices[n]) && voices[n].tag == tag && voices[n].data == adpcm ) return true;
    }
    return false;
}

void audioStopTag(int tag) {
    uint32_t irqs = save_and_disable_interrupts();
    for (int n=0; n<AUDIO_VOICES; n++) {
        if ( voices[n].tag == tag ) voices[n].data = 0;
    }
    restore_interrupts( irqs );
}

bool audioBusy(void) {
    for (int n=0; n<AUDIO_VOICES; n++) {
        if ( playing(&voices[n]) ) return true;
    }
    return false;
}

void audioStop(void) {
    uint32_t irqs = save_and_disable_interrupts();
    for (int n=0; n<AUDIO_VOICES; n++) {
        voices[n].data = 0;
    }
    restore_interrupts( irqs );
}
