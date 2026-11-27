# stewie-pinball
Stewie mini pinball machine as a stand-alone desktop toy, driven by a Raspberry Pi Pico. 

https://sternpinball.com/game/family-guy/

https://youtu.be/Mf2ijYRtEzU

https://youtu.be/dwQbJAziybQ 

https://youtu.be/de2w1HFm3PM

<table><tr>
<td><img src="docs/pxl_20201015_185411723.jpg"></td>
<td rowspan="2"><img src="docs/PXL_20210104_172839154.jpg"></td>
</tr>
<tr><td><img src="docs/PXL_20210104_172726868.jpg"></td></tr>
</table>

## Hardware
* Raspberry [Pi Pico](https://www.raspberrypi.com/products/raspberry-pi-pico/) (RP2040) — main controller
* I2C MCP23017 [Adafruit GPIO Expander](https://learn.adafruit.com/gpio-expander-bonnet) — playfield lamp matrix
* I2C 17x7 LED matrix with PWM IS31FL3731 [PiMoroni ScrollPhatHD](https://shop.pimoroni.com/products/scroll-phat-hd) — score display
* PCM 3W DAC MAX98357 [Adafruit Stereo Speaker Bonnet](https://www.adafruit.com/product/3346) — sound (not yet ported to Pico, see below)
* Solenoid and lamp MOSFETs [IRLB8721](https://cdn-shop.adafruit.com/datasheets/irlb8721pbf.pdf)

### Pico pin usage
Source of truth is [`portable.h`](portable.h).

| GPIO | Function  | Usage |
| ---- | --------- | ----- |
|    0 | uart0_tx  | serial tx |
|    1 | uart0_rx  | serial rx |
|    2 |           | switch flipper left |
|    3 |           | switch start |
|    4 |           | switch flipper right |
|    5 |           | switch shooter |
|    6 |           | fet solenoid flipper left |
|    7 |           | fet solenoid flipper right |
|    8 |           | fet solenoid shooter |
|    9 |           | fet lamp playfield gi |
|   10 |           | fet lamp shoot again |
|   11 |           | playfield led matrix clock (mcp23017) |
|   12 |           | |
|   13 |           | |
|   14 | i2c1_sda  | is31fl3731 display sda |
|   15 | i2c1_scl  | is31fl3731 display scl |
|   16 |           | |
|   17 |           | switch chris_brian |
|   18 |           | switch brian_chris |
|   19 |           | switch drive_signal |
|   20 | i2c0_sda  | mcp23017 sda (addr 0x20) |
|   21 | i2c0_scl  | mcp23017 scl |
|   22 |           | switch peter |
|   25 | led       | built-in LED |
|   26 |           | switch meg |
|   27 |           | switch lois |
|   28 |           | |

## Building

### Pi Pico (primary target)
Requires the [Pico SDK](https://github.com/raspberrypi/pico-sdk).

```
export PICO_SDK_PATH=/path/to/pico-sdk
mkdir build && cd build
cmake ..
make
```

Copy `build/stewie.uf2` to the Pico while holding BOOTSEL. Console output is on USB CDC serial.

### Desktop (simulation)
`make && ./stewie` on a non-Pi host builds against [`linux/portable.c`](linux/portable.c), a single threaded simulation driven from the keyboard (or a piped script):

| Key | Switch |
| --- | ------ |
| `s` | start button (also launches the ball) |
| `d` | ball drains into the shooter lane |
| `l` `m` `p` | Lois, Meg, Peter shots |
| `b` `c` | Brian, Chris loop (the two optos in each order) |
| `z` `x` | left, right flipper |
| `k` | toggle a stuck shooter, to test launch retries |
| `.` | pause 500 ms (scripts) |
| `q` | quit |

e.g. `printf 's......p.l.m.d....' | ./stewie`

### Software design
`portable.h` is a small pigpio-compatible API, so the same game code runs on the Pico ([`pico/portable.c`](pico/portable.c)), desktop, or a full Raspberry Pi. Pico timer callbacks run in interrupt context, so the real work happens in a deferred service routine (`deferredTimers()`) in the main loop.

The game layer follows [Cabin Fever](https://github.com/smdjeff/pinball-cabin-fever): only time critical work (flippers, switch debounce, lamp matrix refresh) happens in interrupt/timer context, everything else runs from the main loop.
* [`timers.c`](timers.c) named game event timers with callbacks, e.g. `setTimer( GAME_TMR, 2000, GAME_BALL_CHECK )`.
* [`switches.c`](switches.c) playfield switch changes are queued by the gpio alert and handed to the game by `switchesDrive()`.
* [`game.c`](game.c) game flow (start, next ball, drain, game over), ball launch with up to 3 retries if the ball doesn't leave the shooter lane, shot scoring and the play modes.

Sound is not implemented on the Pico yet. The old Linux build piped audio to a player via `popen`; the Pico will need an I2S driver (PIO) for the MAX98357.

## Legacy: Raspberry Pi Zero W
The game originally ran on a Pi Zero W using the real pigpio library, with ZeroMQ between the game and the Python display server. That setup is still in the tree but is no longer the main target: [`setup.txt`](setup.txt), [`display-server.py`](display-server.py), [`stewie.service`](stewie.service), [`stewie-display.service`](stewie-display.service), and the `RASPBERRY` path in the `makefile`. The Pi Zero pin map is in this README's git history.

## Game operation
There are only 5 shots and each shot has a corresponding switch. The Peter and Brian shots share a loop so the sequence of the two opto switches triggering determines which shot is taken. Besides these switches, the only other input to game play is time. Outputs include all 22 playfield lamps and the LED display.

### Attract mode
All 22 playfield lamps are strobbed in various *attractive* sequences. 

Implemented: start, Peter, Meg and Chris. Lois and Brian modes are still regular play (each hit lights the next lamp in the column) until flipper power control and the quick draw are written.

### Start mode
At the start of each ball each shot is lit in sequence. Which ever is hit selects the play mode.

### Peter mode

Regular Stewie pinball mode from Family Guy. 30 second timer to hit all 22 playfield lamps for big bonus and light show. Draining results in auto plunge only. Mode is ended at timer expiration.

### Meg mode

Shoot each family member (hit each column once). The mode ends when the ball drains.

### Lois mode

Flipper energy, inspired by King Pin. Collect every family member. Flipper power decreases with each shot. Draining results in auto plunger, mode is ended by zero flip power.

### Chris mode

Evil monkey song plays. Shoot the monkey. A whole column is randomly lit if it's hit double points are awarded. If a 5 second timeout is reached then a new column is chosen. The mode ends when the ball drains.

### Brian mode

Quick Draw, inspired by Cactus Canyon. Lights and flippers are out. Ball centers in trough. Old west song plays. A whole column is randomly lit, on the third lights on and "draw". Points are awarded if it's hit within 5 seconds. Otherwise back to start mode.




