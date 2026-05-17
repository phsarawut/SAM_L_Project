
# SAM_L_Project

## Structure

| Path                             | Purpose                                                                                                                             |
|----------------------------------|-------------------------------------------------------------------------------------------------------------------------------------|
| _build                           | The [CMake build tree](https://cmake.org/cmake/help/latest/manual/cmake.1.html#introduction-to-cmake-buildsystems), can be deleted. |
| cmake                            | Generated [CMake](https://cmake.org/) files. May be deleted if user.cmake has not been added                                        |
| .vscode                          | See [VSCode](https://code.visualstudio.com/docs/getstarted/settings)                                                                |
| .vscode/settings.json            | Workspace specific settings                                                                                                         |
| .vscode/SAM_L_Project.mplab.json | The MPLAB project file, should not be deleted                                                                                       |
| out                              | Final build artifacts                                                                                                               |

## Build and Debug from VS Code on macOS

This workspace has a root CMake project for XC32, OpenOCD, and Cortex-Debug.
The original MPLAB-generated CMake files are kept under `cmake/SAM_L_Project/default`.

### Required tools

```sh
brew install cmake ninja open-ocd arm-none-eabi-gdb
```

XC32 must be installed from Microchip. CMake auto-detects the newest compiler at:

```text
/Applications/microchip/xc32/*/bin/xc32-gcc
```

### Build

```sh
cmake --preset xc32-debug
cmake --build --preset xc32-debug
```

Build outputs:

```text
out/SAM_L_Project/default.elf
out/SAM_L_Project/default.hex
out/SAM_L_Project/default.bin
```

### Flash with OpenOCD

Connect the ATSAML21-XPRO-B Debug USB port, then run:

```sh
openocd -f openocd/atsaml21-xpro-edbg.cfg \
  -c "program out/SAM_L_Project/default.elf verify reset exit"
```

### TARGET USB CDC

Host communication now uses the ATSAML21J18B TARGET USB connector directly as a
USB CDC ACM device. It does not use the EDBG Virtual COM port, SERCOM3, PA22, or
PA23.

Board pins:

```text
PA24 = USB D-
PA25 = USB D+
```

After flashing, connect the TARGET USB connector to the Mac and check:

```sh
ls /dev/cu.usbmodem*
```

Use that `/dev/cu.usbmodemXXXX` port in the Lazarus app. DTR and baud rate are
not used by the firmware transport. Ping should return:

```text
A5 5A FF 01 00 00 00
```

Protocol frame:

```text
A5 5A CMD LEN_LO LEN_HI PAYLOAD CHECKSUM
CHECKSUM = (CMD + LEN_LO + LEN_HI + every payload byte) & 0xFF
ACK CMD  = CMD | 0x80
ACK payload = one status byte
```

Supported commands:

```text
0x01 CMD_SET_TIME          payload: year month day hour minute second
0x10 CMD_BG_BEGIN          payload: width_le16 height_le16
0x11 CMD_BG_DATA           payload: RGB565 big-endian, even length, max 256 bytes
0x12 CMD_BG_END            payload: empty
0x20 CMD_SET_CLOCK_COLOR   payload: RGB565 big-endian, 2 bytes
0x7F CMD_PING              payload: empty
```

Clock digits use black for inactive seven-segment bars. `CMD_SET_CLOCK_COLOR`
changes the active time/date digits, colons, and date separators.

### Debug with VS Code

Install the `Cortex-Debug` extension, open this folder in VS Code, and press `F5`.

The launch configuration uses:

```text
OpenOCD: /opt/homebrew/bin/openocd
GDB:     /opt/homebrew/bin/arm-none-eabi-gdb
SVD:     ~/.mchp_packs/Microchip/SAML21_DFP/3.8.229/saml21b/svd/ATSAML21J18B.svd
```

### Notes

XC32 v5.10 targets the Cortex-M0+ device through Microchip flags:

```text
-mprocessor=ATSAML21J18B
-mdfp=$HOME/.mchp_packs/Microchip/SAML21_DFP/3.8.229/saml21b
```

The plain GNU Arm flags `-mcpu=cortex-m0plus -mthumb` are the equivalent CPU
selection, but the installed XC32 wrapper rejects them directly.
