# stewie-board

KiCad project for the RP2350B + USB-C PD controller board. Design notes and pin map: [`docs/custom-board.md`](../../docs/custom-board.md).

Started from Raspberry Pi's RP2350B Minimal KiCad design (MIT, `hardware/reference/rp2350b-minimal/`), which supplies the MCU, core regulator, crystal, flash, SWD and BOOTSEL/RUN buttons. The Micro-B connector, the 3.3 V LDO and the two 2x26 GPIO headers were removed.

Hierarchical, one root sheet and four children:

| Sheet | Size | Contents |
| ----- | ---- | -------- |
| `rp.kicad_sch` | B | RP2354B (2 MB flash inside; external flash U2, C7, R6 do-not-fit), crystal, USB data, SWD, buttons (the reference design, moved as-is) |
| `power.kicad_sch` | B | USB-C (USB4105-GF-A), STUSB4500 PD sink, VBUS switch, bulk caps, coil current sense and fault comparator, 5 V / 3.3 V bucks, power flags |
| `audio.kicad_sch` | A | two MAX98357A and the speaker terminals |
| `io.kicad_sch` | B | coil drivers (AND gate, 1k gate resistor, 10k pulldown, FET, flyback diode, connector, laid out like the shaker board), lamp drivers, switch RC inputs, lamp matrix / switch / display / debug connectors, spare GPIO header J13, status LED |

Nets that cross sheets are global labels named for what they do, matching `boards/pins-stewie-board.h` (`SOLENOID_FLIPPER_LEFT`, `LED_MATRIX_D0`, `SDA1` ...); spare pins keep their GPIO names and go to J13. Power rails are power symbols. The single-sheet version before the split is `stewie-board-backups/stewie-board-single-sheet-before-split.kicad_sch`.

## Status: schematic draft, not yet reviewed

* The PCB file is still the unmodified reference layout. In KiCad open the PCB and run **Tools > Update PCB from Schematic** (F8) to bring in the new parts; the removed parts drop out. Layout is not started.
* ERC shows no errors. Remaining warnings are the spare GPIO labels, the reference design's library names (`RPI_DB`, `RPI_COMPILED`), and the FET symbols using pin numbers 1/2/3 like the shaker board.
* Rail assumption: **20 V / 100 W** (STUSB4500), 60 V-class parts so 28 V stays possible later. Not the 28 V EPR variant discussed earlier.

## Verify before layout

* STUSB4500 hookup (DISCH, VSYS, VBUS_VS_DISCH, VDD, decoupling) against its datasheet; its NVM must be programmed for 20 V.
* AP63203/AP63205 inductor values and EN pin limits against the datasheet.
* AOD476: Vds 60 V or better and Rds(on) at 3.3 V gate drive. The P-FET for the VBUS switch is a placeholder (Vgs rating of 25 V or more).
* MAX98357A SD_MODE channel-select resistors (100k left, 560k right) against its datasheet.
* USB-C receptacle is GCT USB4105-GF-A, using KiCad's stock symbol (`Connector:USB_C_Receptacle_USB2.0_16P`) and footprint (`Connector_USB:USB_C_Receptacle_GCT_USB4105-xx-A_16P_TopMnt_Horizontal`, rated 5 A, with KiCad's 3D model). Confirm the 5 A VBUS rating in GCT's current datasheet.
* The over-current comparator is a limit, not a latch. A coil stuck on at 20 V is still a firmware watchdog problem.
