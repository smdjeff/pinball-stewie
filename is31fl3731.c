#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#include <assert.h>
#include "portable.h"

#include "is31fl3731.h"
    
    
#define ISSI_REG_PICTUREFRAME           0x01
#define ISSI_REG_SHUTDOWN               0x0A
#define ISSI_COMMANDREGISTER            0xFD
#define ISSI_BANK_FUNCTIONREG           0x0B 

    
#ifndef _swap_int16_t
#define _swap_int16_t(a, b)             \
  {                                     \
    int16_t t = a;                      \
    a = b;                              \
    b = t;                              \
  }
#endif

static const int width = 17;
static const int height = 7;
static const int i2c_bus = 1;
static const int i2c_addr = 0x74;

static int i2c_handle = -1;
static uint8_t _frame = 0;


static void selectBank(uint8_t bank) {
   // printf("selectBank\n");
   i2cWriteByteData( i2c_handle, ISSI_COMMANDREGISTER, bank );
}

static void writeRegister8(uint8_t bank, uint8_t reg, uint8_t data) {
   // printf("writeRegister8\n");
   selectBank(bank);
   i2cWriteByteData( i2c_handle, reg, data );
}

// leds the scroll phat hd actually has, from pimoroni's scrollphathd setup():
// 9 rows of (matrix a, matrix b), bit 7 of each unused, last matrix b unused
static const uint8_t enablePattern[18] = {
  0x7f,0x7f, 0x7f,0x7f, 0x7f,0x7f, 0x7f,0x7f, 0x7f,0x7f,
  0x7f,0x7f, 0x7f,0x7f, 0x7f,0x7f, 0x7f,0x00,
};

void is31fl3731Init(void) {
    printf("is31fl3731Init\n");
    i2c_handle = i2cOpen( i2c_bus, i2c_addr, 0/*i2cFlags*/ );
    assert( i2c_handle );

    // reflashing the pico doesn't power cycle the chip, so don't trust any of
    // its registers. same sequence as adafruit's is31fl3731 _init().
    writeRegister8(ISSI_BANK_FUNCTIONREG, ISSI_REG_SHUTDOWN, 0x00);

    // config 0x00-0x0d to 0: picture mode, frame 0, no autoplay, no blink,
    // no audio sync, no breath
    char config[ 1 + 14 ] = {0,};
    config[0] = 0x00;
    selectBank( ISSI_BANK_FUNCTIONREG );
    i2cWriteDevice( i2c_handle, config, sizeof(config) );

    for (uint8_t f = 0; f < 8; f++) {
        selectBank( f );
        char enable[ 1 + 18 ];
        enable[0] = 0x00; // led control registers
        memcpy( &enable[1], enablePattern, sizeof(enablePattern) );
        i2cWriteDevice( i2c_handle, enable, sizeof(enable) );

        char off[ 1 + 18 + 144 ] = {0,};
        off[0] = 0x12; // blink control 0x12-0x23 then pwm 0x24-0xb3, all 0
        i2cWriteDevice( i2c_handle, off, sizeof(off) );
    }

    usleep(10 * 1000);
    writeRegister8(ISSI_BANK_FUNCTIONREG, ISSI_REG_SHUTDOWN, 0x01);

    _frame = 0;
    is31fl3731Clear();
    is31fl3731Show( 0 );
    is31fl3731Show( 0 ); // both frames blank
}

// frames are drawn into a ram buffer and sent in one i2c burst, double
// buffered across chip frames 0 and 1 so nothing tears mid update
static uint8_t buf[144];

void is31fl3731Clear(void) {
  memset( buf, 0x00, sizeof(buf) );
}

// pimoroni scroll phat hd: 17x7 pixels wired onto the chip's 144 led grid.
// mapping is _pixel_addr() + show() from pimoroni's scrollphathd library.
// the old display-server.py ran it rotated 180 degrees, keep that.
#define DISPLAY_ROTATE_180  1

void is31fl3731DrawPixel(int16_t x, int16_t y, uint16_t color) {
  if ((x < 0) || (x >= width))
    return;
  if ((y < 0) || (y >= height))
    return;
  if (color > 255)
    color = 255;

#if DISPLAY_ROTATE_180
  x = (width - 1) - x;
  y = (height - 1) - y;
#endif

  // show() passes y flipped, then _pixel_addr() splits the two halves
  y = (height - 1) - y;
  if (x > 8) {
    x = x - 8;
    y = 6 - (y + 8);
  } else {
    x = 8 - x;
  }
  buf[ x * 16 + y ] = color;
}

// level 0..255 scales the whole frame, with a rough gamma so fades look even
void is31fl3731Show(uint8_t level) {
  _frame = !_frame;
  uint8_t out[ 1 + sizeof(buf) ];
  out[0] = 0x24; // first pwm register, the chip auto increments
  for (int i=0; i<sizeof(buf); i++) {
    uint32_t v = ( (uint32_t)buf[i] * level ) / 255;
    out[1+i] = ( v * v ) / 255;
  }
  selectBank( _frame );
  i2cWriteDevice( i2c_handle, (char*)out, sizeof(out) );
  writeRegister8( ISSI_BANK_FUNCTIONREG, ISSI_REG_PICTUREFRAME, _frame );
}
