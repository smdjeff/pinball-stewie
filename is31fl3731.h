#ifndef _IS31FL3731_H_
#define _IS31FL3731_H_

#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
    
// pimoroni scroll phat hd, 17x7
//   is31fl3731Clear(), is31fl3731DrawPixel()... into a ram buffer, then
//   is31fl3731Show(level) sends it to the chip in one i2c write
void is31fl3731Init(void);
void is31fl3731Clear(void);
void is31fl3731DrawPixel(int16_t x, int16_t y, uint16_t color);
void is31fl3731Show(uint8_t level);


#endif //_IS31FL3731_H_
