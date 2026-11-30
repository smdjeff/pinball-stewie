#ifndef _PINS_PICO_H_
#define _PINS_PICO_H_

//////////////////////////////////////////////////////////////////////////
// connections of stewie pinball machine to the pico. the pico sits in a
// red robotics pico 2 pi adapter, so these are the pico pins that land on the
// pi zero header pins the harness was wired to. see the README pin table.

#define SERIAL_TX                0    // uart0_tx
#define SERIAL_RX                1    // uart0_rx
#define SWITCH_FLIPPER_LEFT      2
#define SWITCH_START             3
#define SWITCH_FLIPPER_RIGHT     4
#define SWITCH_SHOOTER           5
#define SOLENOID_FLIPPER_LEFT    6
#define SOLENOID_FLIPPER_RIGHT   7
#define SOLENOID_SHOOTER         8
#define LAMP_PLAYFIELD           9
#define LAMP_SHOOT_AGAIN         10
#define LED_MATRIX_CLK           11    // MCP23017
#define GPIO_UNUSED_12           12
#define AUDIO_I2S_LRCLK          13   // speaker bonnet, pi bcm19
#define DISPLAY_SDA              14   // i2c1_sda
#define AUDIO_I2S_DIN            15   // speaker bonnet, pi bcm21
#define SWITCH_LOIS              16   // pi bcm20, moved off bcm23 for the display
#define SWITCH_CHRIS_BRIAN       17
#define SWITCH_BRIAN_CHRIS       18
#define SWITCH_DRIVE_SIGNAL      19
#define MCP23017_SDA             20   // i2c0_sda
#define MCP23017_SCL             21   // i2c0_scl
#define SWITCH_PETER             22
#define GPIO_NA_23               23
#define GPIO_NA_24               24
#define PICO_LED                 25   // built in LED
#define SWITCH_MEG               26  
#define DISPLAY_SCL              27   // i2c1_scl, pi bcm23
#define AUDIO_I2S_BCLK           28   // speaker bonnet, pi bcm18

// i2c buses, for i2cOpen()
#define I2C0_SDA                 MCP23017_SDA
#define I2C0_SCL                 MCP23017_SCL
#define I2C1_SDA                 DISPLAY_SDA
#define I2C1_SCL                 DISPLAY_SCL

#endif // _PINS_PICO_H_
