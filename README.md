# STM32 A/B Bootloader — Remote Firmware Update

## Overview

This project enables remote firmware updates for an STM32F103 using an ESP32 as a Wi-Fi gateway. The STM32 stores two applications in separate Flash slots (A and B). Users can switch between the installed applications using a push button, or update the inactive slot by uploading firmware to the ESP32 web server.

After reset, the bootloader waits five seconds for a button press. If no button is pressed, it boots the selected application.

- **PA0:** Switch to the other installed firmware (manual recovery).
- **PA1:** Request a firmware update.

## Flash memory layout

The STM32 has 128 KiB of Flash, divided into 1 KiB pages.

```text
Higher address
0x08020000  +---------------------------+  End of Flash (exclusive)
            |       Application B       |
            |      42 KiB, p86–127      |
0x08015800  +---------------------------+
            |       Application A       |
            |       43 KiB, p43–85      |
0x0800AC00  +---------------------------+
            | Metadata B | 1 KiB, p42   |
0x0800A800  +---------------------------+
            | Metadata A | 1 KiB, p41   |
0x0800A400  +---------------------------+
            |         Bootloader        |
            |       41 KiB, p0–40       |
0x08000000  +---------------------------+
Lower address
```

Slot pages can be configured in the bootloader. The start addresses follow this formula:

```c
address = 0x08000000 + page * 1024;
```

If the page layout changes, update the application linker address, vector table and ESP32 slot size limits accordingly. This layout requires a chip with at least 128 KiB of Flash.

## ESP32–STM32 connection


```text
ESP32                       STM32F103
GPIO17 (TX2) -------------> PA10 (RX1)
GPIO16 (RX2) <------------- PA9  (TX1)
GND          -------------- GND
```

- UART: 115200 baud, 8N1, 3.3 V logic; common GND.
- Connect PA0 and PA1 buttons to 3.3 V (internal pull-down enabled).

## How to use

1. Flash the STM32 bootloader at `0x08000000` using ST-Link. Program the ESP32 with the Arduino gateway code and configure its Wi-Fi credentials.
2. Build two firmware binaries with the correct Flash start addresses in Keil (**Options for Target → Target → IROM1**):

   | File | Start address | Maximum size |
   | --- | --- | --- |
   | `firmware_A.bin` | `0x0800AC00` | 43 KiB (`0xAC00`) |
   | `firmware_B.bin` | `0x08015800` | 42 KiB (`0xA800`) |

   Link each firmware for its own slot and configure its vector table accordingly. To export BIN automatically, add this command under **User → After Build/Rebuild**:


3. Open the ESP32 Serial Monitor to obtain its IP address. From a computer on the same Wi-Fi network, open that IP in a browser (for example, `http://192.168.1.5/`).
4. Select and upload both `firmware_A.bin` and `firmware_B.bin`. The ESP32 stores them separately in SPIFFS.
5. Reset the STM32 and press **PA1 within five seconds**. The bootloader requests the required slot; the ESP32 sends the matching BIN over UART. On a fresh board, install A first, then reset and update again to install B.
6. To switch firmware, reset and press **PA0 within five seconds**. To boot normally, reset without pressing a button.

**Note:** Verify that both applications work before switching slots. Recovery is manual in the current implementation; automatic rollback and power-loss-safe updates are not implemented.
