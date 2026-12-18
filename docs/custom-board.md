# Custom board: RP2350B + USB-C PD (draft)

One board replacing the Pico, the Pico 2 Pi adapter, the MCP23017 bonnet, the speaker bonnet and the FET board. Starting point for the schematic, not a finished design. Source of truth for what the firmware needs today is [`portable.h`](../portable.h).

## Do we still need the expander?

No. Signals the firmware uses today:

| Group | Signals |
| ----- | ------- |
| Switches (inputs) | 9 (flipper L/R, start, shooter, lois, chris_brian, brian_chris, peter, meg) + 1 drive signal held low |
| Solenoid FETs | 3 (flipper L, flipper R, shooter), the flippers PWM |
| Lamp FETs | 2 (playfield GI, shoot again) |
| Lamp matrix | 1 clock + 8 data bits (today behind the MCP23017) |
| I2S audio | 3 |
| Display I2C | 2 |
| UART | 2 (optional, stdio is on USB) |
| **Total** | **31** (the MCP23017 itself costs another 2 for I2C) |

The RP2350B's 48 GPIO covers that with room to spare. Bonuses:

* The 8 matrix data bits become 8 contiguous GPIO written in one `gpio_put_masked()` (or a small PIO program) instead of an I2C transaction per byte, so the matrix refresh gets much cheaper.
* The 10 ms row alternation no longer depends on I2C timing.
* Even the 30-GPIO RP2350A would nearly fit, but not with the PD controller signals, ADC sensing or any spare. The B is the right part.

RP2350B notes:

* GPIO 40-47 are the ADC inputs on the B (the A only has 26-29). Good place for VBUS and coil current sensing.
* A PIO block sees either GPIO 0-31 or 16-47 (GPIOBASE); keep each PIO function's pins inside one window.
* The SDK needs a custom board header (`boards/stewie.h`) with `PICO_RP2350A 0`, so GPIO 32-47 are usable.
* Pull-ups only on the switch inputs (as now). Check the RP2350-E9 errata on input pull-downs before using any.

## Block diagram

```
USB-C ──► CC pins ──► PD EPR sink controller ──► disconnect switch ──► VBUS (28 V EPR, 20 V fallback)
  │                                              │
  │ D+/D-                                        ├──► bulk caps ──► solenoid FETs ──► flippers, shooter
RP2350B                                          ├──► buck 5 V ──► MAX98357 ──► speaker
  │  QSPI flash (16 MB), 12 MHz xtal             │              ├──► lamp FETs (GI, shoot again)
  │                                              │              └──► Stern lamp matrix board
  │  3.3 V (core 1.1 V is on-chip)               └──► buck/LDO 3.3 V ──► RP2350B, flash, display
  └─► switches, matrix data/clk, I2S, I2C display, PD status, ADC sense
```

## USB-C power

Plain USB-C is 5 V, which can't pulse a pinball coil. The board is a **USB-PD EPR sink** that negotiates **28 V at 5 A = 140 W**.

* **Source**: a 140 W GaN charger (28 V / 5 A EPR) plus a **5 A e-marked EPR cable**. 140 W chargers also offer 20 V / 5 A (100 W), 15 V, 9 V and 5 V, so the board can fall back (see below). Chargers of 65 W or less, and any non-EPR cable, can't run it.
* **Sink controller must support PD 3.1 EPR.** The draft board uses ST's **STUSB4531** (PD 3.2, EPR through the MCU in hybrid mode, see `hardware/stewie-board/`). STUSB4500 and CH224K are SPR-only (20 V max) and are out. Candidates to check against their datasheets before choosing: AP33772S, CH224Q. Needs: request 28 V with 20 V then 5 V fallback, I2C readback of the negotiated contract, and a gate driver for a VBUS disconnect switch.
* **VBUS disconnect switch (required)**: USB limits the capacitance a device may present at 5 V before negotiation, and even a few hundred uF bank would trip the charger on plug-in. The PD controller closes a back-to-back P-FET (or load switch with slew control) only after the 28 V contract, and the bulk caps sit behind it.
* **Coils**: left flipper, right flipper and shooter are the same part (27-950, 090-5046-01-ND), **20 V DC**, about 3.1-3.6 A peak each (roughly 5.5-6.5 ohm). At 28 V they are over-voltaged, so **every coil must be PWM'd at an effective 20 V**: duty = 20 / VBUS (71% at 28 V, 100% at 20 V). Firmware reads VBUS from the ADC (GPIO 40) and scales, so the 28 V, 20 V and 15 V contracts all work. Use a PWM frequency above audible (20 kHz or more) so the coil current ripple stays small.

### Fault safety

Full-on at 28 V is 28 V / 6 ohm = 4.7 A, about 130 W in the coil (twice rating), which cooks it in seconds. A hung firmware is now a fire risk, so the safety does not rely on firmware alone:

* Each FET gate is `PWM AND ENABLE` (one 74LVC08 quad: three gates for the coils, the fourth makes ENABLE from the MCU's arm pin AND the over-current comparator). ENABLE is a shared signal that is high only when PD power-good is true, the MCU asserts it, and a hardware over-current latch hasn't tripped.
* Over-current latch: a shunt in the common coil return into a comparator (about 5-6 A trip) that latches ENABLE off until the MCU clears it.
* Gate pulldowns (10k) so a resetting or unconfigured MCU leaves every coil off. The RP2350 hardware watchdog also drops ENABLE.
* Firmware limits max on-time per coil and refuses duty above 20 / VBUS.
* Optional: a PTC or fast fuse on the coil rail as a last resort.

### Power budget

At 28 V the budget is 140 W. Coil power at the effective 20 V:

| Load | Power |
| ---- | ----- |
| One coil, pull-in | 62-72 W |
| Both flippers at once | 125-145 W |
| Both flippers + shooter | up to 216 W |

* One flipper fits easily. Both flippers at once (up to 145 W + about 5 W for logic) are at or above 140 W, which is 5 A on the cable. So still **stagger the left, right and shooter pull-ins by a few ms** and keep pull-in as short as the flipper allows (200 ms is `SOLENOID_ON_MS` in [`flippers.c`](../flippers.c); measure what's needed). Both flippers + shooter never fires together in play.
* On the 20 V / 5 A fallback (100 W) only one coil can pull in at a time; firmware serializes them. On a 15 V or 9 V contract, disable the coils (too weak).
* 2 x 220 uF 50 V low-ESR polymer behind the disconnect switch, plus the 10 uF ceramics. Their real job is the PWM hold current: each held flipper draws ~3 A pulses at the PWM frequency, about I*D*(1-D)/(f*dV) = 75 uF per coil at 20 kHz for 0.5 V ripple (190 uF at today's 8 kHz), and ~1.5 A RMS ripple each, so the ripple current rating matters more than the capacitance. A bigger bank also makes the VBUS switch's inrush worse. Capacitors cannot cover a sustained shortfall (the deficit over 200 ms is hundreds of thousands of uF); stagger and current limit do.
* **Hold duty**: the firmware holds at 30% PWM on this board (`SOLENOID_HOLD` in `flippers.c`), a starting point. The Pico build holds at 80%: if the coil is ~6 ohm that would be about 53 W per held flipper continuously, which exceeds the supply with both held and overheats the coils. Hold current in real machines is a fraction of pull-in. Plan on 20-35% of the effective 20 V, tuned by measuring coil current and temperature.

### Ratings at 28 V

* EPR 28 V sources are +/-5% (up to ~29.4 V), plus hot-plug ringing. We only ever request 28 V, but sources can advertise higher PDOs, so protect accordingly.
* TVS on VBUS: SMCJ33A class (33 V standoff, clamps ~53 V).
* Power FETs: **60 V minimum**. Flyback Schottkys: 60 V, 5 A (SS56 class, SMC). Bulk caps: 50 V. Buck converter inputs: 40 V or better.
* USB-C receptacle: a 5 A rated power-pin part (many are 3 A), VBUS and GND pins paralleled, 2 oz copper or wide pours on the 28 V path.
* 5 V and 3.3 V rails from bucks off VBUS (28 V in rules out linear regulators). MAX98357 stays on 5 V.

### Reusing the shaker board's low-side switch

Same stage as `sega-custom-ic/millmax-jig/shaker`: AOD476 (TO-252) low-side FET, 1k gate resistor (0603), 10k gate pulldown (0603), 1N5819WS flyback across the load. Per coil (flipper L/R, shooter), with these checks:

* **AOD476**: confirm Vds is **60 V or better** and that Rds(on) is specified at Vgs = 3.3 V (the 74LVC08 output). The shaker drives small loads; 3.6 A coils are a harder test. If the 3.3 V figure is poor, add a gate driver.
* **1N5819WS is too small and too low voltage** for a flipper coil: 40 V, 1 A, SOD-323. The flyback diode carries the full coil current at turn-off and the freewheel current during PWM. Use a 60 V, 5 A SMC Schottky. The lamp FETs have no flyback diodes: lamps aren't inductive.
* **Flyback diodes are on the board, one per coil.** The existing coils have no diodes across them (checked on the machine), so these are the only suppression: anode to the FET drain, cathode to the coil supply rail, same orientation as D1 in the shaker schematic. Place each one at the coil connector pins so the loop is short, and size it for the coil current (60 V, 5 A SMC Schottky, not the 1N5819WS).
* 1k + 10k gate network is fine (1k damps ringing; the 10k keeps coils off through a reset).
* 100 uF at 5 V does not carry over: use the 50 V bank above.
* The old TIP122 Darlington dropped 1-2 V and ran hot; the AOD476 doesn't.

### PD housekeeping

* The RP2350's USB D+/D- (27 ohm series resistors) are only for the console and BOOTSEL; PD runs on the CC lines.
* Firmware must read the PD power-good and the VBUS ADC and refuse to enable coils unless the contract is 20 V or higher.

## Pin map

Implemented in [`boards/pins-stewie-board.h`](../boards/pins-stewie-board.h), built with `cmake -DSTEWIE_BOARD=custom`. The schematic is the source of truth; the table below is the original plan.

Contiguous groups, peripheral-friendly (I2C0 SDA/SCL on n%4 = 0/1, I2C1 on n%4 = 2/3). Not final until the schematic.

| GPIO | Function |
| ---- | -------- |
| 0-1 | UART0 TX/RX (debug, optional) |
| 2-9 | lamp matrix data D0-D7 |
| 10 | lamp matrix clock |
| 11 | spare |
| 12-20 | switches: flipper L, flipper R, start, shooter, lois, chris_brian, brian_chris, peter, meg |
| 21 | spare (the "drive signal" is held low, so tie it to GND on the board instead) |
| 22, 23 | flipper L / R solenoid FETs (PWM) |
| 24 | shooter solenoid FET |
| 25 | GI lamp FET |
| 26 | shoot again lamp FET |
| 27-29 | I2S DIN, BCLK, LRCLK (consecutive, simpler PIO program than today); feeds two MAX98357A, left and right, as on the speaker bonnet |
| 30-31 | I2C1 SDA/SCL, display (IS31FL3731) |
| 32 | PD power-good |
| 33 | status LED |
| 34 | coil ENABLE out (gates the AND gates on each coil FET) |
| 35 | over-current latch status in (clear via ENABLE low) |
| 36-37 | I2C0 SDA/SCL, PD controller config/readback |
| 38 | PD controller ALERT (STUSB4531) |
| 39 | spare |
| 40 | ADC: VBUS sense |
| 41 | ADC: coil current sense |
| 42-47 | spare (ADC-capable) |

About a dozen spare after this, enough for a tilt switch, a second display, or more lamp/solenoid outputs.

## Other decisions to carry in

* **Flash**: RP2354B, the RP2350B with 2 MB flash stacked in the package (about $1.50, vs $1 for the RP2350B plus a separate QSPI flash). The firmware with today's sounds is 1.59 MB, leaving about 500 KB (a minute of ADPCM speech). The reference design's external flash (U2) stays as a do-not-fit footprint in case more is ever needed; a second QSPI device on chip select 1 (GPIO0) is the other option.
* **Display**: keep the Scroll pHAT HD on a connector for now (it is a module). Putting the IS31FL3731 on the board is a later step.
* **Lamp matrix**: the Stern shift register board stays external. J11 carries D0-D7, CLK, GND and +5V only (pin 12 unconnected); the data is 3.3 V, as it is from the MCP23017 bonnet today.
* **Lamps**: 5 V, like every logic board in the current build (3.3 V or 5 V). The GI and shoot-again lamps run from +5V (no flyback diodes, lamps aren't inductive); +20V goes only to the coils.
* **Programming**: SWD header, BOOTSEL and reset buttons, test points on every rail.

## Open questions

1. **Coils**: settled, 20 V and about 3.6 A peak each. Remaining: how long the flipper actually needs full current to pull in, and the lowest hold duty that still holds the ball. Both come from bench measurement and set how far the budget shrinks.
2. **Lamp supply**: settled, 5 V. Check the 5 V buck (LMR51420, 2 A) covers the lamps, the lamp matrix and both MAX98357A at full volume.
3. **Connectors**: keep the old Pi Zero harness working (a 2x20 header footprint wired to the same pins), or move to JST/screw terminals and rewire?
4. **Form factor**: any size or mounting constraints inside the cabinet?

## Schematic

Draft in [`hardware/stewie-board/`](../hardware/stewie-board/README.md). The MCP23017 is gone: the lamp matrix data is GPIO 2-9 and the clock GPIO 10. Audio is two MAX98357A (left/right); both speakers come out on the J16 Molex header.
