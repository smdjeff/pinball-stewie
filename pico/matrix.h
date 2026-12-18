#ifndef _MATRIX_H_
#define _MATRIX_H_

#include <stdint.h>

// custom board only: the lamp matrix scanned by a pio state machine fed by
// dma, see matrix.pio. rows are 32 bit words, 4 bytes lsb first.
// pin_base is the lowest of the 8 consecutive data gpio. reversed: the data
// lines are wired d7 on pin_base ... d0 on pin_base+7, so each byte is bit
// reversed on its way to the pio.
#include <stdbool.h>
void matrixPioInit(unsigned pin_base, unsigned pin_clk, unsigned row_us, bool reversed);
void matrixPioSetRow(int row, uint32_t word);

#endif // _MATRIX_H_
