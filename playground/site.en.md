+++
source = "8e1a3d35d5"
+++

The demo firmware is the tool the community used to learn what the ESP32-S3 can do before starting work on Pocket Detector. Flash it onto a board, connect a phone or laptop to the board’s hotspot, and the control page opens automatically. From the web page you can try each of the chip’s features and see what the board can actually do. At a workshop, people meeting the ESP32 for the first time can also flash this one first and play with it.

## Features you can try

| Section | Contents |
|---|---|
| Chip information | Model, cores and clock speed, chip temperature, flash and PSRAM usage, free memory |
| RGB LED | Control the board’s color light with a color picker |
| Touch pins | Live readings of capacitive touch values on a few pins. The numbers change when your finger touches them |
| Transfer speed | Download test data from the board to measure the Wi-Fi speed |
| Wi-Fi scan | Nearby access points, signal, channel and encryption |
| Bluetooth scan | A 3-second passive scan that lists Bluetooth devices nearby |
| Compute performance | Integer and floating-point math, hardware-accelerated SHA-256 and AES, memory copy speed, and the speedup from vector instructions |
| External Wi-Fi | Connect the board to your home network as well, with the hotspot staying on |
| OTA update | Upload a firmware file, download one from a URL, or check for new versions regularly |

A phone can also connect to the board over Bluetooth and type text commands in a Bluetooth terminal app, without joining the Wi-Fi. Pair first before connecting, by entering the 6-digit pairing code shown on the control page.

## Installation

The demo firmware is a development tool: the hotspot password is always `playground` and OTA updates do not check signatures. So it is not offered for web installation. You can only build and flash it yourself with PlatformIO:

```bash
git clone https://github.com/anoni-net/esp32.git
cd esp32/playground
pio run -t upload
```

For installing PlatformIO and details on flashing, see [Install firmware]({root}install/).

## Privacy design

The hotspot and the Wi-Fi used for outside connections switch to a new random address at every boot, and Bluetooth uses random addresses that change regularly, so neither people nearby nor the router it connects to can recognize this board by a fixed address. Setting up Wi-Fi over Bluetooth sends the Wi-Fi password, so pairing with encryption is always required first, and the password is not written to the event log.
