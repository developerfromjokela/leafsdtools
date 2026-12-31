# Leaf SD Tools
<img src="https://github.com/developerfromjokela/leafsdtools/blob/master/leafsdtool.jpeg" height="400">
<img src="https://github.com/developerfromjokela/leafsdtools/blob/master/leafsdtool_qy8.jpeg" height="400">
Modify, backup and unlock your Head Unit with all-in-one utility.
No hardware modifications are required.

## Current working functionality
- [x] Backup NAND
- [x] Write NAND
- [x] Lock/Unlock SD cards using slot A
- [x] Read&Write SRAM and VFlash (User Data)
- [x] Retrieve SD Card pin
- [x] Read&Write Product INF
- [x] Disable IMMO handshake / SECURE screen
- [x] Undo a factory reset: restore the vehicle configuration, NissanConnect included (QY8XXX)
- [x] Experimental flashing of AudioMicon (Audio CPU)

### What ALL OS covers on QY8602NC

In an offline emulator test with LeafSDTools 116-beta and firmware
`G218ENNI.120`, **ALL OS** covered 506 of the 512 blocks in the 64 MiB image.
The first and last three blocks (384 KiB at each end) came from the intact
backing image.

After a controlled interruption left one 128 KiB block erased, the update
environment still worked. A retry with the same backup restored the missing
block. The entire image matched before leaving update mode, including the
768 KiB inherited from the backing image. This test leaves damage to those
regions, sudden power loss and recovery on physical hardware unverified.

## Using the program
You'll need a full-size SD card (or micro-SD with an adapter), with at least ~10 GB for versions~ **(starting from version 110, 1GB is enough)** of capacity.
Download latest disk image release of LEAF SD tools and write it to the SD with tools like:
- LeafSDTools Companion Restore function ([github.com/developerfromjokela/leafsdtools_companion](https://github.com/developerfromjokela/leafsdtools_companion))
- balenaEtcher
- DD (`dd if=./LeafSDTools-100-beta.img of=/dev/<device> bs=8M status=progress`)
- Win32DiskImager

**[Check user reports of compatible SD cards](https://github.com/developerfromjokela/leafsdtools/wiki/SD-Card-Compatibility-table)**

## Launching
Launching the program happens from diagnostic menu of Head Unit.
Have your SD card flashed with latest disk image available in releases.

Supported Head Unit models: QY7XXX (CARWINGS), QY8XXX (NissanConnect)

### GUIDE FOR QY7XXX
1. With the head unit fully booted, enter the map view.
2. Turn off media
3. Press three times "MAP" button, then press media on/off button two times and finally press "MAP" button once again.
4. Open Confirmation/Adjustment menu and scroll to Software Update menu
5. Start the update process. Head unit should reboot.
6. Once prompted a YES/NO dialog, remove SD from MAP Slot (B) and insert your own SD card with flashed image.
7. Turn off the car and start it again.

To exit from Software Update mode, insert stock SD card back and press YES when cancellation option comes available.  

> With version 104 and newer, you can also exit Software Update mode by pressing EXIT UPDATE button in main menu

### GUIDE FOR QY8XXX
1. Tilt the screen and remove SD. Insert SD with Leaf SD Tools
2. If LeafSDTools does not launch automatically, turn ACC power off and turn back on. The program should boot in a moment, 5-10 sec.
3. When you are done, REMEMBER TO EXIT UPDATE! Otherwise you will be stuck in update mode.


TO EXIT THE PROGRAM:
1. Press Exit Update
2. Confirm the exit
3. Once green screen appears, remove the SD and insert your stock card in. Turn off and back on, you'll boot back to the OS.

**NOTE FOR QY7XXX ONLY! If you do unlock your Map SD, make sure it is locked before exiting update mode! Head Unit won't boot back if SD is unlocked. If you still managed to do that, follow this guide: https://github.com/developerfromjokela/leafsdtools/wiki/Booting-LeafSDTools-without-working-SD-card-(test-mode-pin,-QY7XXX)**


## Undo a factory reset (QY8XXX)
A factory reset from the diagnostic menu wipes the vehicle configuration (the CONF block in NAND). The unit then believes the car has no TCU, so the NissanConnect / CARWINGS menu is gone and Telema does not start. Camera, sonar, Bluetooth name and other items are reset as well. [CONF_ITEMS.md](CONF_ITEMS.md) lists every item.

### Before a reset: CONF BACKUP
`PRODUCT INF` > `CONF BACKUP` reads all 136 items through the firmware's `SYS_CNF_read` and saves them to `conf_<product id>_<serial>.txt` on the SD card. It is a small text file, one item per line. Make one while the unit still works and keep a copy somewhere else.

### After a reset: UNDO RESET
`PRODUCT INF` > `UNDO RESET` shows the items it would change and waits for a touch. No touch within 10 seconds cancels. It refuses on a unit that is not a QY8 Leaf or e-NV200.

- **With a backup of this unit on the SD card**, it writes back every item that differs from the backup, so the unit ends up as it was. It checks first that the backup comes from the same model and that every item has the length this firmware expects. The IMMO check (item 0F) is never restored; use `DISABLE IMMO` for that.
- **Without a backup**, it writes the values every configured Leaf shares. They were the same on 8 units (AZE0 and ZE1, EU, US and JP), and a reset breaks all of them: body shape, vehicle type, steering switch, HVAC, TCU (the NissanConnect gate), background, opening animation, drive type, the economy constants, antenna, the Bluetooth name (`MY LEAF`) and the empty app slots. An e-NV200 gets its own body shape and vehicle type. The audio region code (item 45) follows the unit's region, read from the second byte of the product ID (0x30 EUR, 0x20 US, 0x10 JPN): 01 for EUR and JPN, 00 for US. The review screen shows the region it found, for example `Product 1830: EUR`. An unknown byte, or a region that does not fit the destination in item 02, leaves item 45 as it is.
- **What needs a backup.** The camera, sonar and guide-line settings (items 32, 33, 37, 39, 3A and 34), maintenance and vehicle settings (19, 1A), traffic sign recognition (2F), the audio amp type (3B) and the part number (87) belong to the single car. Item 33 needs calibration data. UNDO RESET leaves them alone without a backup and lists them on screen. A reset wipes them, and the only way back is a backup made on this unit before the reset, or a NAND backup. The other region items (02, 03, 46) are filled in by the reset from the unit's region code, so they are not touched.

Each item is written through `SYS_CNF_write` and read back. The screen shows the id of every item that matched and a FAIL line for any that did not, and `leafsdtools.log` has the old and new value of each. The firmware updates the checksum, both copies of the block and the `CMPL` mark. Wait for the result line before you leave the screen or cut the power.

To undo an UNDO RESET, rename the `conf_<product id>_<serial>_before.txt` it saved to the plain name (`conf_<product id>_<serial>.txt`) and run `UNDO RESET` again. Without an SD card in the unit it still works, but saves no `_before` file; the screen says so before you confirm.

A backup from another unit of the same model is accepted if you rename it to this unit's file name. The screen then shows the other serial. The camera type, parking sensors and part number in it are that car's, so pick a donor with the same equipment, and use one only when your own backup is gone.

## Building
See [BUILDING.md](BUILDING.md).
