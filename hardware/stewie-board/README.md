# stewie-board

KiCad project for the RP2350B + USB-C PD controller board. Design notes and pin map: [`docs/custom-board.md`](../../docs/custom-board.md).

Started from Raspberry Pi's RP2350B Minimal KiCad design (MIT, `hardware/reference/rp2350b-minimal/`), which supplies the MCU, core regulator, crystal, flash, SWD and BOOTSEL/RUN buttons. The Micro-B connector, the 3.3 V LDO and the two 2x26 GPIO headers were removed.

Hierarchical, one root sheet and four children:

| Sheet | Size | Contents |
| ----- | ---- | -------- |
| `rp.kicad_sch` | B | RP2354B (2 MB flash inside; external flash U2, C7, R6 do-not-fit), crystal, USB data, SWD (J1 do-not-fit), buttons (the reference design, moved as-is) |
| `power.kicad_sch` | B | USB-C (USB4105-GF-A), STUSB4531 PD sink (hybrid mode), VBUS switch, bulk caps, coil current sense and fault comparator, 5 V / 3.3 V bucks, power flags |
| `audio.kicad_sch` | A | two MAX98357A; speaker outputs and +3V3/+5V/GND on J16 (H2, Molex 39532-1008) |
| `io.kicad_sch` | B | coil drivers (AND gate, 1k gate resistor, 10k pulldown, FET, flyback diode, connector, laid out like the shaker board), lamp drivers, switch RC inputs, lamp matrix / display connectors, spare GPIO + debug UART header J13, status LED. Off-board wiring on Molex 39532-1008 EuroStyle headers (5.08 mm, right angle, 39530-0008 plugs): J15 (H1, top edge) MEG, GI and shoot-again lamps, three coils, +20V x2; J17 (H3, left edge) switches FL to PETER |

Nets that cross sheets are global labels named for what they do, matching `boards/pins-stewie-board.h` (`SOLENOID_FLIPPER_LEFT`, `LED_MATRIX_D0`, `SDA1` ...); spare pins keep their GPIO names and go to J13. Power rails are power symbols. The single-sheet version before the split is `stewie-board-backups/stewie-board-single-sheet-before-split.kicad_sch`.

## Status: schematic draft, not yet reviewed

* The PCB file is still the unmodified reference layout. In KiCad open the PCB and run **Tools > Update PCB from Schematic** (F8) to bring in the new parts; the removed parts drop out. Layout is not started.
* ERC shows no errors. Remaining warnings are the spare GPIO labels, the reference design's library names (`RPI_DB`, `RPI_COMPILED`), and the FET symbols using pin numbers 1/2/3 like the shaker board.
* Rail assumption: **20 V / 100 W**, 60 V-class parts so 28 V stays possible later. The STUSB4531 can do 28 V EPR, but only with the MCU running the EPR messages (hybrid mode).
* PD sink is the **STUSB4531QTR** (QFN-16, 3x3 mm, no exposed pad) in place of the STUSB4500. Symbol `stewie:STUSB4531QTR` (`stewie.kicad_sym`) and footprint `stewie:QFN-16_3x3mm_P0.5mm` (`stewie.pretty`, 0.30 x 1.00 mm pads per the DS15023 Fig. 13 recommended footprint, no exposed pad) are project-local. Support parts follow ST's EVAL-SCS007V1 (`reference/eval-scs007v1/`).

## Verify before layout

* STUSB4531 hookup against its datasheet (DS15023): pinout (Fig. 2), package (no exposed pad, Table 26) and land pattern (Fig. 13) are checked against it. Placement around U3 follows the EVAL-SCS007V1 layout. Still check VDD range, the VBUS_VS_DISCH (1.5k 1206, ~0.27 W pulse at 20 V) and DISCH (1k) resistor ratings, DAC_ADD0 = 100k for the I2C address, and that GPOD can be set up as power good.
* NVM: 5 V only at boot, so the board comes up at 5 V and the RP2354B asks for 20 V. Check whether VBUS_EN_SNK closes the VBUS switch on the 5 V contract (it puts the bulk caps on VBUS at plug-in); if so, hold it off until the 20 V contract.
* 5 V and 3.3 V bucks are TI **LMR51420XDDCR** (U6, U7: 4.5-36 V in, 2 A, 500 kHz PFM, adjustable), replacing the out-of-stock AP63205WU/AP63203WU. Values follow SLUSEF6C Table 9-1 (500 kHz): 5 V = 10 uH, RFBT/RFBB 100k/13.7k (R55/R56); 3.3 V = 8.2 uH, 100k/22.1k (R57/R58); 2 x 22 uF 16 V out each. Input is 10 uF 50 V bulk plus a 100 nF 50 V HF cap per buck (C64, C65) at VIN/GND. EN is pulled to VIN through 100k (no UVLO divider: the board has to run on the 5 V PD contract before asking for 20 V). Symbol `stewie:LMR51420XDDCR`, footprint `stewie:SOT-23-6_TI_DDC0006A` (TI land pattern: 1.1 x 0.6 mm pads, 0.95 mm pitch, 2.7 mm row spacing).
* Buck inductors: Bourns SRN6045TA-100M (L2, 5 V) and SRN6045TA-8R2M (L3, 3.3 V). At 20 V in, ripple is ~37% (5 V) and ~34% (3.3 V) of 2 A. TI suggests Isat above the 5.1 A max current limit (4 A in its example); confirm the SRN6045TA ratings against that, or accept that a hard short may saturate them briefly before hiccup protection kicks in.
* Buck layout follows SLUSEF6C Fig. 9-10: inductor next to SW, 100 nF right at VIN/GND with GND run under the IC on top, output caps at the inductor's VOUT end, boot cap SW side on B.Cu, VOUT sense on B.Cu around the cluster. Still to route: VBUS_IN from J2 to the buck inputs, and +5V / +3V3 out to their loads.
* Coil/lamp FETs Q2-Q6 are Infineon IPD50N06S4L12ATMA2 (60 V, logic-level, TO-252). The AOD476 from the shaker board is rated only 20 V Vds, which leaves no margin on the 20 V rail once flyback and PD tolerance are added. Rds(on) is specified at 4.5 V, not the 3.3 V the 74LVC08 gives; add a gate driver if the 3.3 V figure turns out poor.
* VBUS switch is two back-to-back P-FETs (Q7, Q1, sources joined) so the bulk caps can't back-feed VBUS through a body diode when the source drops. Both are AOD417 (P-channel, 30 V, Vgs ±20 V) from stock. The R10/R50 divider (100k/22k) puts about 16 V on the gate at 20 V, so this only holds for the 20 V rail: 28 V needs 40 V+ FETs and a larger R50. C63 (100n) across gate-source slows turn-on to limit the bulk-cap inrush; check the charger doesn't trip.
* ADC sensing: the VBUS divider (R14 100k / R15 12k / C30 100n) sits next to the RP2354B, east of COIL_ENABLE, and crosses under COIL_ENABLE to GPIO 40 on a short B.Cu jumper; the long run from the +20V strip is +20V itself, not the divider node. The INA180 output feeds the LMV331 trip comparator directly, and the ADC (GPIO 41) through R59 1k / C66 10n (ADC_COIL_FILT, ~16 kHz). INA180 IN- is Kelvin-sensed at R17's GND pad through net tie NT1 (net ISNS_N, B.Cu run), so plane drop from the coil return doesn't add to the reading.
* USB ESD: PJGBLC24C (SOD-323, bidirectional) on CC1, CC2, D+ and D- (D6-D9). 24 V standoff so the CC lines survive a short to 20 V VBUS. VBUS keeps D1 (SMF24A, SOD-123FL).
* MAX98357A SD_MODE channel-select resistors (100k left, 560k right) against its datasheet.
* USB-C receptacle is GCT USB4105-GF-A, using KiCad's stock symbol (`Connector:USB_C_Receptacle_USB2.0_16P`) and footprint (`Connector_USB:USB_C_Receptacle_GCT_USB4105-xx-A_16P_TopMnt_Horizontal`, rated 5 A, with KiCad's 3D model). Confirm the 5 A VBUS rating in GCT's current datasheet.
* The over-current comparator is a limit, not a latch. A coil stuck on at 20 V is still a firmware watchdog problem.
