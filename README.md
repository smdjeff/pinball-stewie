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
* PCM 3W DAC MAX98357 [Adafruit Stereo Speaker Bonnet](https://www.adafruit.com/product/3346) — sound, I2S from the Pico's PIO (see [Sound](#sound))
* Solenoid and lamp MOSFETs [IRLB8721](https://cdn-shop.adafruit.com/datasheets/irlb8721pbf.pdf), on a FET board at the bottom of the header stack
* Red Robotics Pico 2 Pi adapter (v0.4), puts the Pico on a Pi 40 pin header

### Pico pin usage
Source of truth is [`boards/pins-pico.h`](boards/pins-pico.h). The custom board ([`hardware/stewie-board`](hardware/stewie-board/README.md)) has its own map in [`boards/pins-stewie-board.h`](boards/pins-stewie-board.h).

The Pico sits in a Red Robotics [Pico 2 Pi](https://www.hackster.io/news/the-pico-2-pi-adaptor-plate-proves-that-sometimes-it-s-the-simple-things-in-life-that-help-out-7f27e1de6208) adapter (v0.4), which routes Pico pins onto a standard 40 pin Pi header. The Adafruit GPIO Expander Bonnet and the FET board stack on that header, and the harness is the one from the original Pi Zero build. So the Pico pin numbers aren't arbitrary: each one is the Pico pin the adapter routes to the Pi pin that wire was already on.

| Pico GPIO | Pi BCM | Header pin | Usage |
| --------- | ------ | ---------- | ----- |
| 0 | 14 txd | 8 | serial tx (stdio is on USB) |
| 1 | 15 rxd | 10 | serial rx |
| 2 | 11 sclk | 23 | switch flipper left |
| 3 | 10 mosi | 19 | switch start |
| 4 | 9 miso | 21 | switch flipper right |
| 5 | 8 ce0 | 24 | switch shooter |
| 6 | 4 | 7 | fet solenoid flipper left (pwm hold) |
| 7 | 17 | 11 | fet solenoid flipper right (pwm hold) |
| 8 | 27 | 13 | fet solenoid shooter |
| 9 | 22 | 15 | fet lamp playfield gi |
| 10 | 5 | 29 | fet lamp shoot again |
| 11 | 6 | 31 | playfield lamp matrix clock |
| 12 | 13 | 33 |  |
| 13 | 19 | 35 | audio i2s lrclk, speaker bonnet |
| 14 | 26 | 37 | i2c1 sda, is31fl3731 display |
| 15 | 21 | 40 | audio i2s data, speaker bonnet |
| 16 | 20 | 38 | switch lois |
| 17 | 16 | 36 | switch chris_brian (opto) |
| 18 | 12 | 32 | switch brian_chris (opto) |
| 19 | 7 ce1 | 26 | switch drive signal (common, held low) |
| 20 | 2 sda | 3 | i2c0 sda, mcp23017 bonnet (addr 0x20) |
| 21 | 3 scl | 5 | i2c0 scl, mcp23017 bonnet |
| 22 | 25 | 22 | switch peter |
| 25 | - | - | built-in LED |
| 26 | 24 | 18 | switch meg |
| 27 | 23 | 16 | i2c1 scl, is31fl3731 display |
| 28 | 18 | 12 | audio i2s bclk, speaker bonnet |
| - | 0 / 1 | 27 / 28 | not connected on the adapter |
| -  | -       | mcp23017 GPA0 | lamp matrix data D0 (row select, inverted, in the first byte) |
| -  | -       | mcp23017 GPA1 | lamp matrix data D1 (row select, inverted, in the first byte) |
| -  | -       | mcp23017 GPA2 | lamp matrix data D2 |
| -  | -       | mcp23017 GPA3 | lamp matrix data D3 |
| -  | -       | mcp23017 GPA4 | lamp matrix data D4 |
| -  | -       | mcp23017 GPA5 | lamp matrix data D5 |
| -  | -       | mcp23017 GPA6 | lamp matrix data D6 |
| -  | -       | mcp23017 GPA7 | lamp matrix data D7 (blanks all lamps when high) |
| -  | -       | mcp23017 GPB0-7 | unused (configured as outputs) |

Two I2C buses: i2c0 for the MCP23017 (the bonnet hardwires it to the Pi's SDA/SCL), i2c1 for the Scroll pHAT HD (0x74). On the Pi Zero they shared one bus.

The playfield lamp matrix is the Stern shift register board (Family Guy manual p.142). Each refresh ([`stewie-lamps.c`](stewie-lamps.c)) writes four bytes on MCP23017 port A, latching each one with a pulse on GPIO 11: the row select byte, then the column data bytes for chris/lois, peter, and brian/meg. The two rows alternate every 10 ms.

The speaker bonnet keeps its Pi Zero pins (BCM18/19/21). To make room on its own i2c1 bus, the display's SCL moved from BCM21 to BCM23, and the Lois switch moved from BCM23 to BCM20.

## Building

### Pi Pico (primary target)
Requires the [Pico SDK](https://github.com/raspberrypi/pico-sdk), plus `python3` and macOS's built-in `afconvert` to build the sounds. The sound files aren't in git, fetch them first with [`sounds/download.sh`](sounds/download.sh); without them the firmware still builds, just silent. `Old west music.wav` (Brian mode) isn't in that download: it's a western track cut to 40 s, 24 kHz mono, and goes in `sounds/` with the rest.

```
export PICO_SDK_PATH=/path/to/pico-sdk
mkdir build && cd build
cmake ..
make
make flash    # picotool, reboots a running pico into BOOTSEL by itself
```

This builds for the Pico in its adapter. For the custom RP2350B board use its own build dir:

```
mkdir build-custom && cd build-custom
cmake -DSTEWIE_BOARD=custom ..
make
```

Or copy `build/stewie.uf2` to the Pico while holding BOOTSEL. Console output is on USB CDC serial.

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

### Sound
* [`pico/i2s.pio`](pico/i2s.pio) I2S for the speaker bonnet. The adapter puts its three pins on non-consecutive Pico pins, so BCLK is the side-set, DIN the out pin and LRCLK the set pin.
* [`pico/audio.c`](pico/audio.c) a small mixer, 16 kHz mono on both channels. Two DMA channels ping-pong over 8 ms buffers into the PIO, and the DMA interrupt mixes up to 5 voices (one is the music loop) into the buffer that just finished. A new clip replaces one still playing from the same group, so two hits don't stack, but a hit plays over the launch.
* [`tools/mksounds.py`](tools/mksounds.py) runs at build time: resamples the wavs (24 kHz, which the MAX98357 doesn't support) to 16 kHz with `afconvert` and compresses them to IMA ADPCM, 4:1, so they fit in flash with the firmware (about 1.86 of 2 MB with the old west song). Which clips go with which sound, and their volume, is the `GROUPS` table at the top.
* [`sounds.c`](sounds.c) `soundPlay()` picks a random clip from the group, `soundCount()` the "n to go" callouts, `soundMusic()` loops a track and leaves it alone if it's already on.

## Legacy: Raspberry Pi Zero W
The game originally ran on a Pi Zero W using the real pigpio library, with ZeroMQ between the game and the Python display server. That setup is still in the tree but is no longer the main target: [`setup.txt`](setup.txt), [`display-server.py`](display-server.py), [`stewie.service`](stewie.service), [`stewie-display.service`](stewie-display.service), and the `RASPBERRY` path in the `makefile`. The Pi Zero pin map is in this README's git history.

## Game operation
There are only 5 shots and each shot has a corresponding switch. The Chris and Brian shots share a loop so the sequence of the two opto switches triggering determines which shot is taken. Besides these switches, the only other input to game play is time. Outputs include all 22 playfield lamps, the LED display and sound.

Start plays a multiball callout and the main theme loops under the game. Launches, hits and drains each have a few clips, a column completed in regular play gets that character's line, and game over gets a Stewie line.

### Attract mode
All 22 playfield lamps are strobbed in various *attractive* sequences. Like Cabin Fever, a flipper press gets a random line (Stewie, or Quagmire's giggety), unless the flippers were pressed in the last minute.

Implemented: start, Peter, Meg, Lois, Chris and Brian.

### Start mode
At the start of each ball each shot is lit in sequence. Which ever is hit selects the play mode.

### Peter mode

Regular Stewie pinball mode from Family Guy. 30 second timer to hit all 22 playfield lamps for big bonus and light show. Draining results in auto plunge only ("1 more time"). Mode is ended at timer expiration. The timed event music plays, each completed column calls out "n to go", and all 22 lamps get the jackpot.

### Meg mode

Shoot each family member (hit each column once), with "n to go" callouts and a jackpot for the whole family. The mode ends when the ball drains.

### Lois mode

Flipper energy, inspired by King Pin. Collect every family member. Flipper power decreases with each shot. Draining results in auto plunger, mode is ended by zero flip power. The flippers start with 8 shots of energy. Each shot lowers the pull-in PWM duty, from full down to 40% on the last shot (`LOIS_ENERGY`, `LOIS_MIN_POWER` in [`game.c`](game.c), still to be tuned on the bench). At zero the flippers go dead, and the drain that follows loses the ball. Collecting the whole family scores the jackpot and recharges the flippers.

### Chris mode

Chris' theme music plays. Shoot the monkey. A whole column is randomly lit if it's hit double points are awarded. If a 5 second timeout is reached then a new column is chosen. The mode ends when the ball drains.

### Brian mode

Quick Draw, inspired by Cactus Canyon. Lights and flippers are out. Ball centers in trough. Old west song plays. A whole column is randomly lit, on the third lights on and "draw". Points are awarded if it's hit within 5 seconds. Otherwise back to start mode. In the firmware the dead flippers let the ball drain to the shooter lane, which starts the countdown: the target column flashes three times (`BRIAN_FLASH_MS`), and on the third the lights and flippers come back, the display says "Draw!" and the ball auto-launches. A hit within `BRIAN_DRAW_MS` scores 500 and sets up another standoff. The old west song loops through the whole mode (`Old west music.wav`, a 40 s cut of a western track, not part of the Family Guy sound set).




