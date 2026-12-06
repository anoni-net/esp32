+++
title = "Connect to the device"
lead = "A board with the firmware installed opens its own Wi-Fi. Connect a phone or computer to it and use it in the browser, with no app to install and no internet needed."
source = "559994e8b8"
+++

## Turn on the board’s Wi-Fi

1. Power the board: a USB cable to a power bank, a phone charger or a computer all work
2. Hold the `BOOT` button on the board for 2 seconds and release it when the light changes color
3. The board starts blinking cyan every 3 seconds and the buzzer beeps once (if you connected one). The Wi-Fi is now on

If you connected a small screen (OLED), it shows the Wi-Fi name and a QR code. Scan it with your phone’s camera to connect directly, without typing the password.

## Connect with a phone

1. Open your phone’s Wi-Fi settings and find the name that starts with `BLE-Tracker-` followed by four letters or digits
2. Enter the password `anoni-tracker`
3. The panel opens automatically. If it doesn’t, open a browser and type `http://192.168.4.1` in the address bar

Your phone will say this Wi-Fi has “no internet connection”. That is normal: the board does not connect to any outside network.

- **iPhone**: closing the window that pops up disconnects you right away. To keep the panel open for a long time, tap “Cancel” and then “Use Without Internet”, or go to “Settings → Connection” on the panel and turn off “Open panel automatically when joining the hotspot”, then open `http://192.168.4.1` in Safari
- **Android**: the phone asks whether to stay connected. Choose to stay connected
- **Phone with a VPN on**: the VPN may block the connection to the board. If the panel won’t open, pause the VPN first

If you don’t have a board yet, you can [try the panel on the web]({root}demo/pocket-detector/) first. It is the same page as the one in the firmware.

## Connect with a computer

1. In your computer’s Wi-Fi menu, choose the name that starts with `BLE-Tracker-` and enter the password `anoni-tracker`
2. A Mac may open the panel automatically. If it doesn’t, open a browser and type `http://192.168.4.1`

While the computer is on the board’s Wi-Fi it cannot reach the internet. Remember to switch back to your usual Wi-Fi when you are done.

## Connect a phone with a USB cable {#usb}

Pocket Detector can also connect to a phone with a single USB cable, with no Wi-Fi. The phone powers the board at the same time, so you only need your phone and a cable when you go out, and people nearby cannot pick up the board’s Wi-Fi.

1. Use a USB-C cable that carries data; a charge-only cable will not work
2. Plug one end into the board’s port labeled `USB` (not `COM`) and the other into your phone
3. When the board’s light shows orange for 2 seconds, the phone has recognized it
4. Open the browser and type `http://192.168.7.1` in the address bar

iPhone needs a USB-C model (iPhone 15 or later) with iOS 17 or later. While plugged in, the phone keeps using mobile data or Wi-Fi as usual; the board does not handle the phone’s traffic. Android phones have not been tested yet.

Do not connect the board’s two ports to different power sources at the same time, for example `COM` to a computer and `USB` to a phone.

## After you first connect

Go to “Settings → Name and password” on the panel and change the Wi-Fi name and password. The default password is published on this site, so anyone can know it. You can change the name to something unremarkable, so people nearby can’t easily tell that you carry a detector.

The first time you open the panel, the board sets its time from your phone.

## Updating later {#update}

The board can download new versions published by the community over the internet, without connecting to a computer again:

1. Go to “Settings → Firmware” on the panel and enter the name and password of your home or office Wi-Fi under “Wi-Fi for updates”. The ESP32-S3 supports 2.4 GHz Wi-Fi only
2. Tap “Allow update”, then within 60 seconds briefly press the `BOOT` button on the board. The light flashes purple quickly. This step confirms that you are holding the board yourself, so someone nearby who knows the password cannot replace the firmware for you
3. Tap “Check and install update”. The board connects to the Wi-Fi, downloads the new version, installs it and restarts automatically. If it is already up to date, it tells you so

If there is no Wi-Fi with internet access near the board, [connect your phone with a USB cable](#usb) first, then tap “Download with phone and install” in step 3 instead, and skip the Wi-Fi for updates. Your phone downloads the new version over its own mobile data and hands it to the board, which installs it only after checking the file is intact. The phone needs internet access, and you still need to press `BOOT` in step 2.

If you don’t want to update by hand every time, you can turn on “Auto update” in the same place (turning it on also requires a press of BOOT to confirm). The board then updates itself whenever that Wi-Fi is nearby. If you use an iPhone’s Personal Hotspot as the Wi-Fi for updates, the phone has to leave the board’s Wi-Fi first before the Personal Hotspot accepts connections.

## Turn it off when done

Hold the `BOOT` button for 2 seconds again. The light turns green, the buzzer gives one long beep and the Wi-Fi is off. You can also tap “Turn all off” on the panel. If no phone has been connected for 10 minutes, the board turns off its Wi-Fi by itself.

While the Wi-Fi is on, devices nearby can see it, so turn it off when you are done. After that the board goes back to only receiving, sending no signals, and detection continues as usual.

## If you can’t connect

- **No `BLE-Tracker-` Wi-Fi to be found**: check that the board’s light blinks cyan every 3 seconds. A green light means the Wi-Fi is off. Hold BOOT for 2 seconds again
- **Forgot the name or password you set**: hold the `BOOT` button for 10 seconds. The light flashes yellow quickly, and when it changes to quick white flashes, release it. The board goes back to factory settings and the name and password return to the defaults. The alert history and logs are kept
- **The page won’t open**: check that the phone is still connected to the board’s Wi-Fi and that the address starts with `http://`, not `https://`
- **The connection keeps dropping**: on an iPhone, choose “Use Without Internet” as described above. On Android, choose to stay connected

## For developers

The panel is served by a web server in the firmware. The hotspot address is always `192.168.4.1`, and a captive portal using DNS and DHCP makes phones open the page automatically. You can also connect over the Bluetooth text channel (Nordic UART Service). The pairing code is shown on the panel and the serial port. For the commands and the process, see [the notes in the source](https://github.com/anoni-net/esp32/tree/main/pocket-detector#%E6%89%8B%E6%A9%9F%E9%80%A3%E7%B7%9A) (in Chinese).
