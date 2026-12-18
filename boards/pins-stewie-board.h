#ifndef _PINS_STEWIE_BOARD_H_
#define _PINS_STEWIE_BOARD_H_

//////////////////////////////////////////////////////////////////////////
// hardware/stewie-board: rp2354b (rp2350b + 2 MB flash), usb-c pd, one board.
// taken from the schematic netlist. differences from the pico build:
//  * no mcp23017, the lamp matrix data is 8 consecutive gpio (D7-D0, reversed)
//  * no switch drive signal, the switch common is ground on the board
//  * coils only fire with COIL_ENABLE high (and no over-current fault),
//    see pd.c
//  * i2s pins are consecutive (bclk, lrclk, din)

#define SERIAL_TX                0    // uart0_tx, on J13 pin 10
#define SERIAL_RX                1    // uart0_rx, on J13 pin 11
#define LED_MATRIX_BASE          12   // lamp matrix data = gpio 12-19, J11, wired reversed:
#define LED_MATRIX_REVERSED      true //   d7 on gpio 12 ... d0 on gpio 19 (straight run to J11)
#define LED_MATRIX_CLK           20
#define SWITCH_FLIPPER_LEFT      47   // switches: 1k + 10n each, common is gnd, J17 (MEG on J15)
#define SWITCH_FLIPPER_RIGHT     46   // most switches sit on the top-edge gpio (42-47) next to
#define SWITCH_START             45   // their resistors; adc not used, internal pull-ups only
#define SWITCH_SHOOTER           44
#define SWITCH_LOIS              43
#define SWITCH_CHRIS_BRIAN       42
#define SWITCH_BRIAN_CHRIS       4    // bottom-left of the rp
#define SWITCH_PETER             3    // left edge of the rp, next to R35/R36
#define SWITCH_MEG               2
#define SOLENOID_FLIPPER_LEFT    22   // pwm 3a, through the coil enable AND gate
#define SOLENOID_FLIPPER_RIGHT   23   // pwm 3b
#define SOLENOID_SHOOTER         24
#define LAMP_PLAYFIELD           25   // GI lamp fet
#define LAMP_SHOOT_AGAIN         26
#define AUDIO_I2S_DIN            30   // both max98357a; next to bclk/lrclk so the three fan out together
#define AUDIO_I2S_BCLK           28
#define AUDIO_I2S_LRCLK          29
#define AUDIO_SD                 21   // amps: high = on (left amp left, right amp right via 220k), low = both off
#define DISPLAY_SDA              10   // i2c1 (nets SDA1 / SCL1), scroll phat hd, J14; bottom edge of the rp, next to J14
#define DISPLAY_SCL              11
#define PD_POWER_OK              32   // stusb4531 GPOD, open drain, low = 20 V contract (not used, pd.c reads it over i2c)
#define STATUS_LED               5    // D5
#define COIL_FAULT_N             34   // over-current comparator, low = fault. input only, never drive it
#define COIL_ENABLE              35   // high arms the coils (EN_HW = this AND FAULT_N)
#define PD_SDA                   8    // i2c0 (nets SDA0 / SCL0), stusb4531; bottom edge of the rp, runs west to U3
#define PD_SCL                   9
#define PD_ALERT                 38   // stusb4531 ALERT, open drain, active low (also on J13)
#define ADC_VBUS                 40   // switched 20 V through 100k / 12k
#define ADC_COIL_CURRENT         41   // ina180a2 (50 V/V) across the 10 mohm coil shunt, 1k / 10n filter
// spare, on header J13: gpio 27, 36, 33, 6, 7 (no adc), with +3V3, GND, the debug uart
// gpio 31, 37, 39 are unused (no-connect). J13 is 1x11: GND, GND, +3V3, PD_ALERT, 36, 33, 6, 7, 27, TX, RX
// (tx, rx) and PD_ALERT for probing

// i2c buses, for i2cOpen()
#define I2C0_SDA                 PD_SDA
#define I2C0_SCL                 PD_SCL
#define I2C1_SDA                 DISPLAY_SDA
#define I2C1_SCL                 DISPLAY_SCL

#endif // _PINS_STEWIE_BOARD_H_
