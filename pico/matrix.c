#include <stdio.h>

#include "pico/stdlib.h"
#include "hardware/pio.h"
#include "hardware/dma.h"
#include "hardware/clocks.h"

#include "matrix.h"
#include "matrix.pio.h"

// cycles per row in matrix.pio, see the comment there
#define ROW_CYCLES 530

static PIO pio = pio0;      // shared with audio, which uses one sm
static int sm = -1;

// the pio scans the two rows forever. the data channel sends both words,
// then chains to the control channel, which rewrites the data channel's read
// address (the trigger alias), starting it over. no irqs, no cpu.
static volatile uint32_t rows[2];
static volatile uint32_t *rows_addr = rows;
static int dma_data = -1;
static int dma_ctrl = -1;

static bool bit_reversed = false;

// reverse the bit order inside each of the 4 bytes (d0..d7 -> d7..d0)
static inline uint32_t reverseBitsInBytes(uint32_t w) {
    w = ( ( w >> 1 ) & 0x55555555u ) | ( ( w & 0x55555555u ) << 1 );
    w = ( ( w >> 2 ) & 0x33333333u ) | ( ( w & 0x33333333u ) << 2 );
    w = ( ( w >> 4 ) & 0x0f0f0f0fu ) | ( ( w & 0x0f0f0f0fu ) << 4 );
    return w;
}

void matrixPioSetRow(int row, uint32_t word) {
    if ( bit_reversed ) word = reverseBitsInBytes( word );
    rows[ row & 1 ] = word; // a single 32 bit store, the pio sees a whole row
}

void matrixPioInit(unsigned pin_base, unsigned pin_clk, unsigned row_us, bool reversed) {
    printf("matrixPioInit\n");
    bit_reversed = reversed;
    matrixPioSetRow( 0, 0x80808080 ); // d7 high everywhere, all lamps blanked
    matrixPioSetRow( 1, 0x80808080 );

    sm = pio_claim_unused_sm( pio, true );
    uint offset = pio_add_program( pio, &lamp_matrix_program );

    pio_sm_config c = lamp_matrix_program_get_default_config( offset );
    sm_config_set_out_pins( &c, pin_base, 8 );
    sm_config_set_sideset_pins( &c, pin_clk );
    sm_config_set_out_shift( &c, true/*lsb first*/, true/*autopull*/, 32 );
    sm_config_set_fifo_join( &c, PIO_FIFO_JOIN_TX );
    float div = (float)clock_get_hz( clk_sys ) * row_us / 1e6f / ROW_CYCLES;
    sm_config_set_clkdiv( &c, div );

    for (unsigned i=0; i<8; i++) {
        pio_gpio_init( pio, pin_base + i );
    }
    pio_gpio_init( pio, pin_clk );
    pio_sm_set_consecutive_pindirs( pio, sm, pin_base, 8, true );
    pio_sm_set_consecutive_pindirs( pio, sm, pin_clk, 1, true );

    pio_sm_init( pio, sm, offset, &c );
    pio_sm_exec( pio, sm, pio_encode_set( pio_y, 31 ) ); // dwell loop count
    pio_sm_set_enabled( pio, sm, true );

    dma_data = dma_claim_unused_channel( true );
    dma_ctrl = dma_claim_unused_channel( true );

    dma_channel_config d = dma_channel_get_default_config( dma_data );
    channel_config_set_transfer_data_size( &d, DMA_SIZE_32 );
    channel_config_set_read_increment( &d, true );
    channel_config_set_write_increment( &d, false );
    channel_config_set_dreq( &d, pio_get_dreq( pio, sm, true ) );
    channel_config_set_chain_to( &d, dma_ctrl );
    dma_channel_configure( dma_data, &d, &pio->txf[sm], rows, 2, false );

    dma_channel_config k = dma_channel_get_default_config( dma_ctrl );
    channel_config_set_transfer_data_size( &k, DMA_SIZE_32 );
    channel_config_set_read_increment( &k, false );
    channel_config_set_write_increment( &k, false );
    dma_channel_configure( dma_ctrl, &k, &dma_hw->ch[ dma_data ].al3_read_addr_trig,
                           &rows_addr, 1, true/*start the scan*/ );
}
