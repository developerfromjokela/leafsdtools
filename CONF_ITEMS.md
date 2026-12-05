# Vehicle configuration items (QY8XXX)

The QY8 head unit keeps the car's factory configuration in the CONF block of the NAND. The firmware reads and writes it one item at a time through `SYS_CNF_read(id, buffer, length)` and `SYS_CNF_write(id, buffer, length)` in `SYS_INF.DLL`. Both return 0 on success and -1 when the id or the length is wrong. There are 0x88 items.

`PRODUCT INF` > `CONF BACKUP` saves all of them, and `UNDO RESET` writes them back or, without a backup, writes the values every Leaf shares. See the README.

The names and value lists below are the firmware's own. They come from the configuration table in `Consult.exe`, the module that talks to the dealer tool, and are copied as written there. The table is the same in the two firmware lines checked (ZE0/AZE0 `G214` and ZE1 `G218`), apart from one extra camera value. The platform is shared with other Nissan and Infiniti models, so many items do nothing on a Leaf.

"After reset" is what a unit holds after `Factory Reset` from the diagnostic menu, read from NAND dumps of two reset units and from the routine in `SYS_INF.DLL` that builds the defaults. "by region" means the firmware picks the default from the unit's own region code: a European unit gets Destination 3, LHD and DAB on.

| ID | Bytes | Name | Values | After reset |
|----|-------|------|--------|-------------|
| 00 | 1 | Vehicle-Body shape |  | FF |
| 01 | 2 | VehicleType |  | FFFF |
| 02 | 1 | Destination | 0=JPN; 1=US; 2=CAN; 3=EUR; 4=PRC; 5=GCC; 6=RUS; 7=ASR; 8=KOR; 9=TWN; 10=SAF; 11=MEX; 12=TKY; 13=THI; 14=HKG; 15=ASIA; 16=MED; 17=INDIA; 18=LAM | by region |
| 03 | 1 | Steering position LHD/RHD | 0=LHD; 1=RHD | by region |
| 04 | 1 | CAN generation | 0=3 Generation; 1=5 Generation | 00 |
| 05 | 1 | STRG-SW | 0=M-CAN type; 1=Navi w VR; 2=D52E type; 3=Navi w/o VR type; 4=NON Navi VR type; 5=NON Navi w/o VR type | 00 |
| 06 | 1 | HVAC | 0=None; 1=06IT Single temp with no operation; 2=06IT dual temp with no operation; 3=08IT dual temp with operation; 4=08IT dual temp with no operation; 5=IT Gen5 Twin Display; 6=EV X12G | 00 |
| 07 | 1 | NAVI | 0=Navi; 1=Non-Navi | 00 |
| 08 | 1 | TCU | 0=without, or low-cost TCU; 1=with | 00 |
| 09 | 1 | Background color | 0=Infiniti 2Display; 1=Infiniti 1Display; 2=Nissan 2Display; 3=Nissan 1Display; 4=EV | 03 |
| 0A | 1 | Opening animation | 0=Infiniti w/ Telema; 1=Infiniti w/o Telema; 2=Nissan w/ Telema; 3=Nissan w/o Telema; 4=EV w/ Telema; 5=EV w/o Telema | 02 |
| 0B | 1 | Clock display | 0=OFF; 1=ON | 01 |
| 0C | 1 | Bluetooth | 0=OFF; 1=ON | 01 |
| 0D | 1 | TPMS Information | 0=OFF; 1=ON (without EUR Regulation); 2=ON (with EUR Regulation); 3=OFF | 00 |
| 0E | 1 | Offroad Information | 0=OFF; 1=ON | 00 |
| 0F | 1 | Anti-theft | 0=without; 1=with | 00 |
| 10 | 1 | Roof gang control | 0=OFF; 1=ON | 00 |
| 11 | 1 | I-KEY gang control | 0=OFF; 1=ON | 00 |
| 12 | 1 | Digital Assistant | 0=OFF; 1=ON | 00 |
| 13 | 1 | Voice recognition | 0=OFF; 1=ON | 01 |
| 14 | 1 | Download APP | 0=OFF; 1=ON | 01 |
| 15 | 1 | TSM Function | 0=OFF; 1=ON | 00 |
| 16 | 1 | Multi Function Meter | 0=OFF; 1=ON | 00 |
| 17 | 1 | Driver Assistance | 0=OFF; 1=ON | 00 |
| 18 | 1 | Average fuel consumption display | 0=Bar graph(DCU calcurates); 1=Numeric number(DCU calcurates); 2=Bar graph from V-CAN; 3=Numeric number from V-CAN | 00 |
| 19 | 1 | Maintenance information | 0=OFF; 1=ON | 00 |
| 1A | 1 | Vehicle Setting | 0=without; 1=with | 00 |
| 1B | 1 | ECO Operation diagnosis (ECO Score) function | 0=OFF; 1=ON | 00 |
| 1C | 1 | fuel consumption information | 0=OFF; 1=ON | 00 |
| 1D | 1 | DiagOnCan Block Size | 0=BS0; 1=BS1 | 00 |
| 1E | 1 | Gas / HEV / EV / Diesel | 0=Gasoline; 1=HEV; 2=EV; 3=Diesel | 00 |
| 1F | 1 | Engine type | 0=Nissan engine; 1=Daimler engine | 00 |
| 20 | 1 | Display counterturn | 0=OFF; 1=ON | 00 |
| 21 | 1 | HEV | 0=OFF; 1=FF type; 2=FR type; 3=FF + 4WD type; 4=FR + 4WD type; 5=4WD | 00 |
| 22 | 1 | Body-shape for only HEV | 0=default; 1=Sedan; 2=SUV; 3=Wagon | 00 |
| 23 | 2 | Curb weight |  | FFFF |
| 24 | 1 | Displacement |  | FF |
| 25 | 2 | Front project area |  | FFFF |
| 26 | 2 | Cd number |  | FFFF |
| 27 | 2 | Motor efficiency |  | FFFF |
| 28 | 2 | Reducer efficiency |  | FFFF |
| 29 | 3 | Maintenance information default number | three bytes: tire, oil filter, engine oil. 0-60 = 0 to 30000 in steps of 500; 63=Default | 3F3F3F |
| 2A | 1 | Unit(distance / speed / fuel consumption) default number | 0=Default; 1=km/l (km/kwh) group; 2=MPG(US) (miles/kwh) group; 3=I/100km (kmh/100km) group; 4=MPG(UK) (mile/kwh) group | 00 |
| 2B | 1 | Temperature unit default number | 0=°C; 1=F; 2=Default | 02 |
| 2C | 1 | TPMS unit default number | 0=psi; 1=kPa; 2=bar; 3=kgf/cm2; 4=Defafult | 04 |
| 2D | 1 | SXM& HD-radio function determination |  | 00 |
| 2E | 1 | P-HEV | 0=without; 1=with | 00 |
| 2F | 1 | Traffic Sign Recognition | 0=without; 1=with | 00 |
| 30 | 1 | CMF1 | 0=without; 1=with | 00 |
| 31 | 15 | DCU setting |  | all 00 |
| 32 | 1 | Camera System | 0=None or AVM ph3; 1=Rear camera; 2=Rear + Side camera; 3=Low-Price AVM or any camera system with Affordable_ITS; 4=FAP + AVM | 01 |
| 33 | 1 | Anticipatory line | 0=wihtout; 1=with (without SBW); 2=with (with SBW) | 00 |
| 34 | 1 | USA regulation compliance | 0=OFF; 1=ON | 00 |
| 35 | 1 | AT, MT | 0=AT or CVT; 1=MT | 00 |
| 36 | 1 | Sonar SW display | 0=OFF; 1=ON | 00 |
| 37 | 1 | Sonar type | 0=None; 1=FR+RR Sonar; 2=RR Sonar | 00 |
| 38 | 1 | Sonar setting on Navi screen | 0=OFF; 1=ON | 00 |
| 39 | 84 | Parameter of anticipatory line/ Steering gear radio |  | all FF |
| 3A | 400 | Parameter of lens |  | all FF |
| 3B | 1 | Audio amp type | 0=5.1ch AMP; 1=4ch AMP; 2=160W; 3=2ch | 02 |
| 3C | 1 | Antenna information 1 | 0=Active; 1=Passive | 00 |
| 3D | 1 | Antenna information 2 | 0=Diver; 1=Non-Diver | 00 |
| 3E | 1 | 2EQ or Audio Pilot | 0=OFF; 1=ON | 00 |
| 3F | 1 | AM EQ | 0=OFF; 1=ON | 00 |
| 40 | 1 | AM loud setting | 0=OFF; 1=ON | 00 |
| 41 | 1 | EQ/Loud setting for HD-AM | 0=OFF; 1=ON | 00 |
| 42 | 1 | EQ/Loud setting for HD-FM | 0=OFF; 1=ON | 00 |
| 43 | 1 | Handsfree volume | 0=-10dB; 1=-9dB; 2=-8dB; 3=-7dB; 4=-6dB; 5=-5dB; 6=-4dB; 7=-3dB; 8=-2dB; 9=-1dB; 10=0dB; 11=+1dB; 12=+2dB; 13=+3dB; 14=+4dB; 15=+5dB | 0A |
| 44 | 1 | Sonar volume | 0=-3dB; 1=-2dB; 2=-1dB; 3=0dB; 4=+1dB; 5=+2dB; 6=+3dB | 03 |
| 45 | 1 | Region code | 0=Region Code1; 1=Region Code2; 2=Region Code3; 3=Region Code4; 4=Region Code5; 5=Region Code6 | 00 |
| 46 | 1 | DAB function | 0=OFF; 1=ON | by region |
| 47 | 1497 | EQ data |  | all FF |
| 48 | 550 | Parameter of hands free |  | all FF |
| 49 | 22 | Name used when searching NCG2k2 for pairing |  | 4D592D434152… |
| 4A | 22 | Name used when searching NCG2k2 for pairing(PRC) |  | E68891E79A84… |
| 4B-86 | 4 | S2 Apps[1] to S2 Apps[60] |  | FFFFFFFF |
| 87 | 5 | Part number |  | all FF |

## Notes

- 08 `TCU` is what the NissanConnect / CARWINGS menu and Telema check. `UNDO RESET` sets it.
- 0F `Anti-theft` is the IMMO check. The `DISABLE IMMO` button clears it.
- 32, 33, 37, 39 and 3A describe the camera and the parking sensors. 39 and 3A hold the guide line and lens parameters. A reset fills them with FF. In the dumps checked they follow the car model, not the single car: all ZE0 units share one lens block and all ZE1 units another. A backup from a like car therefore fits.
- 49 is the Bluetooth name the unit announces, as text padded with zeros. 4A is the same for the PRC market.
- 87 is the configuration part number, five characters of text.
- 23 and 25 to 28 are two-byte numbers, high byte first. 39, 3A, 47 and 48 are data blocks. The rest are one value per byte.
- Camera value 4 (`FAP + AVM`) exists only in the ZE1 firmware.
- The record on NAND has two copies and a checksum. `SYS_CNF_write` updates all of that, so a tool never needs to touch the block directly.
- `UNDO RESET` without a backup writes 00, 01, 05, 06, 08, 09, 0A, 18, 1C, 1E, 25 to 28, 3D, 49 and 4B-86 with the values all eight configured Leaf units shared (the e-NV200 has 59 in 00 and `12 3D` in 01). It sets 45 (the audio region code) from the head unit ID prefix: 01 on an EUR unit (1045, 1082, 1084; item 02 reads 03), 00 on a US unit (1043, 1080; item 02 reads 01) and 01 on a JPN unit (0087; item 02 reads 00). With an unknown prefix or a mismatch it leaves 45 alone. It leaves 02, 03 and 46 to the reset's own region defaults, and 19, 1A, 2F, 32, 33, 34, 37, 39, 3A, 3B and 87 to a backup. Values are in the order `SYS_CNF_read` returns them, so 01 is `12 3B`.
