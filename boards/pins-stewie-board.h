#ifndef _PINS_STEWIE_BOARD_H_
#define _PINS_STEWIE_BOARD_H_

//////////////////////////////////////////////////////////////////////////
// hardware/stewie-board: rp2354b (rp2350b + 2 MB flash), usb-c pd, one board.
// taken from the schematic netlist. differences from the pico build:
//  * no mcp23017, the lamp matrix data is 8 consecutive gpio (D0-D7)
//  * no switch drive signal, the switch common is ground on the board
//  * coils only fire with COIL_ENABLE high (and no over-current fault),
//    see the pd TODO in main.c
//  * i2s pins are consecutive (din, bclk, lrclk)

#define SERIAL_TX                0    // uart0_tx, debug header J113
#define SERIAL_RX                1    // uart0_rx
#define LED_MATRIX_D0            2    // lamp matrix data D0-D7 = gpio 2-9, J110
#define LED_MATRIX_CLK           10
#define SWITCH_FLIPPER_LEFT      12   // switches: 1k + 10n each, common is gnd, J111
#define SWITCH_FLIPPER_RIGHT     13
#define SWITCH_START             14
#define SWITCH_SHOOTER           15
#define SWITCH_LOIS              16
#define SWITCH_CHRIS_BRIAN       17
#define SWITCH_BRIAN_CHRIS       18
#define SWITCH_PETER             19
#define SWITCH_MEG               20
#define SOLENOID_FLIPPER_LEFT    22   // pwm 3a, through the coil enable AND gate
#define SOLENOID_FLIPPER_RIGHT   23   // pwm 3b
#define SOLENOID_SHOOTER         24
#define LAMP_PLAYFIELD           25   // GI lamp fet
#define LAMP_SHOOT_AGAIN         26
#define AUDIO_I2S_DIN            27   // both max98357a
#define AUDIO_I2S_BCLK           28
#define AUDIO_I2S_LRCLK          29
#define AUDIO_SD                 21   // amps: high = on (left amp left, right amp right via 220k), low = both off
#define DISPLAY_SDA              30   // i2c1 (nets SDA1 / SCL1), scroll phat hd, J112
#define DISPLAY_SCL              31
#define PD_POWER_OK              32   // stusb4500 POWER_OK3, open drain
#define STATUS_LED               33   // D107
#define COIL_ENABLE              34   // high arms the coils (EN_HW = this AND FAULT_N)
#define COIL_FAULT_N             35   // over-current comparator, low = fault
#define PD_SDA                   36   // i2c0 (nets SDA0 / SCL0), stusb4500
#define PD_SCL                   37
#define ADC_VBUS                 40   // switched 20 V through 100k / 12k
#define ADC_COIL_CURRENT         41   // ina180a2 (50 V/V) across the 10 mohm coil shunt
// spare, on header J114: gpio 11, 38, 39 and 42-47 (adc 2-7), with +3V3, GND

// i2c buses, for i2cOpen()
#define I2C0_SDA                 PD_SDA
#define I2C0_SCL                 PD_SCL
#define I2C1_SDA                 DISPLAY_SDA
#define I2C1_SCL                 DISPLAY_SCL

#endif // _PINS_STEWIE_BOARD_H_
