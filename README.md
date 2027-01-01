# ARS-AKN dual mesh radio

One ESP32-S3 board that runs **Meshtastic** and **MeshCore**. A startup menu lets you pick which one to use, and each keeps its own settings and messages.

It works with either a small OLED and a 5-way joystick, or a 2.8" touch screen. The board finds out which one is fitted when it starts.

![Startup menu and MeshCore pages on the OLED](docs/oled-screens.png)

## Install in 5 steps

1. **Get the parts** and **wire them** as shown below. Attach the antenna before you power the board.
2. **Download this package** (green **Code** button > **Download ZIP**, or the ZIP from **Releases**) and unpack it.
3. **Install Python 3.10 or newer** from [python.org](https://www.python.org/downloads/) if you don't have it.
4. **Plug in the board** with a USB data cable, using the port marked **COM** or **UART**.
5. **Run the installer:**
   - **Windows:** double-click `install-windows.bat`.
   - **Mac:** open Terminal, type `python3 ` with a space after it, drag `install.py` into the window and press Enter.
   - **Linux:** run `python3 install.py` in the unpacked folder.

The installer finds the board, checks that it is the right type, and asks you to type `ERASE` before it wipes a new board. Installing takes a few minutes. Then press **RST** and the ARS-AKN menu appears.

If the board already has this setup, the installer offers to **update** it and keep the settings, keys and messages.

> Don't use the Meshtastic or MeshCore web flashers, or update the firmware from a phone app. They expect the whole board for themselves and can erase the dual-boot setup. To flash the files yourself, see [Flash by hand](#flash-by-hand).

## Parts

| Part | Exact type |
|---|---|
| Board | ESP32-S3 devkit **N16R8** (16 MB flash, 8 MB PSRAM) with two USB-C ports |
| Radio | Ai-Thinker **Ra-02** (SX1278, 433 MHz) with a 433 MHz antenna |
| Screen, option A | 0.96" OLED, 128x64, **SSD1306**, I2C, 4 pins |
| Buttons for option A | 2-wire analog 5-way joystick (Caddx camera joystick) and one **10k** resistor |
| Screen, option B | 2.8" TFT, 320x240, **ILI9341** with **XPT2046** touch, SPI, 14 pins |

Other ESP32-S3 boards without 16 MB flash and 8 MB PSRAM won't work. The joystick is optional: the board's BOOT button can do the basics.

## Wiring

Full drawing: [docs/wiring-solder-side.svg](docs/wiring-solder-side.svg). **It shows the solder side, so left and right are swapped compared with the top of the board.** `docs/wiring.html` is the same drawing with a tick list; open it in a browser.

**Use 3.3 V for everything. 5 V can destroy the radio.** Unplug the USB before changing any wire.

### Radio (always needed)

| Ra-02 | ESP32-S3 |
|---|---|
| 3.3V | 3V3 |
| GND | GND |
| SCK | GPIO 7 |
| MISO | GPIO 6 |
| MOSI | GPIO 5 |
| NSS | GPIO 4 |
| RST | GPIO 15 |
| DIO0 | GPIO 16 |
| DIO1 | GPIO 17 |

### Option A: OLED and joystick

| OLED | ESP32-S3 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SDA | GPIO 21 |
| SCL | GPIO 2 |

| Joystick | ESP32-S3 |
|---|---|
| Wire 1 | GND |
| Wire 2 | GPIO 1 |
| 10k resistor | between GPIO 1 and 3V3 |

### Option B: touch screen

| Touch screen | ESP32-S3 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| CS | GPIO 14 |
| RESET | GPIO 13 |
| DC | GPIO 12 |
| SDI (MOSI) and T_DIN | GPIO 11 |
| SCK and T_CLK | GPIO 10 |
| LED | GPIO 9 |
| SDO (MISO) and T_DO | GPIO 3 |
| T_CS | GPIO 8 |
| T_IRQ | GPIO 18 |

Fit one screen at a time. If both are connected, the touch screen is used. Leave GPIO 48 empty: on many boards it drives the RGB LED, which lights up if the OLED shares that pin. GPIO 35, 36 and 37 are used inside the board.

## First start

1. **Joystick (OLED version):** in the ARS-AKN menu, hold any direction until it says **Let go**. Then press UP, DOWN, LEFT, RIGHT and the centre when asked, holding each until the screen changes. This is needed once, because every joystick is slightly different. To do it again, hold LEFT for 5 seconds in the menu.
2. **Radio rules:** pick a frequency, power and region that are legal where you are. The Ra-02 only works around 433 MHz. The software limits it to 17 dBm.
3. **Meshtastic:** set your **region** (one of the 433 MHz ones). It does not transmit until you do.
4. **MeshCore:** set your **name** and **time zone** under Settings. Change the Bluetooth PIN from the default `123456` in the phone app.

**To talk to each other, radios must use the same app and the same radio settings.** MeshCore starts with 433.650 MHz, bandwidth 62.5, spreading factor 8, coding rate 4/5 and 10 dBm. Check the **LoRa** page on both radios. Meshtastic radios need the same region, modem preset and channel.

Each board makes its own identity and keys at the first start, so you can install this package on as many boards as you like.

## Everyday use

**Startup menu:** UP and DOWN choose, the centre starts. With no input it opens the last app after 6 seconds. With only the BOOT button: short press = next, hold = start. To change app, press **RST**. **Shut down** puts the board to sleep, and BOOT turns it on again.

**MeshCore on the OLED**

- LEFT and RIGHT change page: Home, Messages, Contacts, Channels, LoRa, Phone, Settings.
- UP and DOWN move or scroll, and the centre opens a menu. In a menu, LEFT goes back.
- **Quick replies send as soon as you select them.** "Write message" opens a keyboard; its **OK** key sends.
- "Announce" on Home tells other radios you exist, so they can add you as a contact. It transmits only when you choose it.

**MeshCore on the touch screen** has tabs for messages, contacts, channels, map and settings.

**Phone apps:** use the normal Meshtastic and MeshCore apps, and run the matching app on the board.

- Both use Bluetooth. The board shows up as two different devices, one per app. MeshCore shows its PIN on the Phone page.
- Meshtastic with the **touch screen** keeps Bluetooth off while its touch interface runs. Use its programming mode for the phone.
- MeshCore can use Wi-Fi instead (2.4 GHz, port 5000). **That port has no password**, so only use it on a network you trust.

## If something goes wrong

| Problem | What to do |
|---|---|
| Installer finds no board | Use the COM/UART port and a data cable. Try another cable, or a USB hub. |
| Installer stops halfway | Run it again. Plug the board straight into the computer, or through a different hub. |
| "Did not answer" | Hold BOOT, press RST once, let go of BOOT, and run the installer again. |
| OLED stays dark | Check SDA on GPIO 21, SCL on GPIO 2, VCC on 3V3. Then press RST. |
| Touch screen stays dark | Check LED on GPIO 9 and VCC. Then press RST. |
| Joystick does nothing | Do the joystick setup in the startup menu. |
| Joystick picks the wrong direction | Do the setup again and hold each direction firmly. Check the 10k resistor. |
| RGB LED always on | Something is connected to GPIO 48. Move it. |
| Small red light always on | Normal. It is the power light. |
| Phone says "Peer removed pairing information" | Forget the device in the phone's Bluetooth settings and pair again. |
| Radio not found | Check the radio's 3.3V and GND, then its seven signal wires. |

`hardware_test/` holds a small Arduino sketch that tests the touch screen and the radio wiring. It never transmits. It replaces the startup menu, so run the installer again afterwards.

## How it works

The 16 MB flash is split so that the menu and each app have their own space:

| Address | Size | Used for |
|---|---|---|
| 0x0 | | Startup code (`bootloader.bin`) |
| 0x8000 | | Flash layout (`partitions.bin`) |
| 0x9000 | 20 KB | Small settings shared by all three, such as the joystick |
| 0xE000 | 8 KB | Which app starts next |
| 0x10000 | 1 MB | ARS-AKN menu (`menu.bin`) |
| 0x110000 | 6 MB | Meshtastic (`meshtastic.bin`) |
| 0x710000 | 4 MB | MeshCore (`meshcore.bin`) |
| 0xB10000 | 2.5 MB | Meshtastic's data |
| 0xD90000 | 2 MB | MeshCore's data |
| 0xFF0000 | 64 KB | Crash report |

- The board always starts the menu. The menu starts the app you pick, and each app sets the menu as the next thing to start. When an app restarts itself after a settings change, the menu goes straight back to it.
- **Screen:** all three look for an OLED on I2C and ask the touch chip for an answer (`launcher/FindScreen.h`).
- **Joystick:** each direction gives a different voltage. The menu learns them once and both apps read them (`launcher/Joystick.h`).
- **Bluetooth:** MeshCore uses its own permanent random address, so phones don't confuse it with Meshtastic.

## Flash by hand

Use this instead of `install.py` if you prefer your own flashing tool. All files are in `firmware/`, and `SHA256SUMS` holds their checksums. Chip: ESP32-S3. Keep the flash mode, speed and size settings as they are in the files ("keep" or "DoNotChgBin").

| File | Address | New board | Update |
|---|---|---|---|
| `bootloader.bin` | 0x0 | yes | no |
| `partitions.bin` | 0x8000 | yes | no |
| `menu.bin` | 0x10000 | yes | yes |
| `meshtastic.bin` | 0x110000 | yes | yes |
| `meshcore.bin` | 0x710000 | yes | yes |

**Or use one file:** `all-in-one.bin` at address **0x0** holds all five. It is for new boards only, because it also clears the shared settings and the joystick setup.

Get [esptool](https://docs.espressif.com/projects/esptool/) 5 with `python3 -m pip install esptool` and open a terminal in the `firmware` folder. If it picks the wrong port, add `--port` and the port name straight after `esptool`.

**New board.** The first command erases everything on it, including settings, keys and messages:

```bash
esptool --chip esp32s3 erase-flash
```

```bash
esptool --chip esp32s3 --baud 921600 write-flash 0x0 all-in-one.bin
```

**Update.** This keeps settings, keys and messages:

```bash
esptool --chip esp32s3 --baud 921600 write-flash 0x10000 menu.bin 0x110000 meshtastic.bin 0x710000 meshcore.bin
```

Espressif's Windows *Flash Download Tool* takes the same files and addresses. Always erase a new board first: old data left behind by other firmware can cause trouble.

## Build it yourself

Needed only if you want to change something. Works on Mac and Linux, with git, Python 3 and `arduino-cli` (or the Arduino IDE on a Mac).

```bash
./setup.sh
```

```bash
./build.sh
```

`setup.sh` downloads the exact versions listed below into `~/esp32-mesh-build`. `build.sh` adds the files from this package, makes the firmware and puts it in `firmware/`. You can build one part with `./build.sh menu`, `./build.sh meshcore` or `./build.sh meshtastic`. Then run `install.py`.

| Folder | Contents |
|---|---|
| `firmware/` | Ready-made firmware and checksums |
| `launcher/` | Startup menu, and the screen and joystick code all three share |
| `meshcore-board/` | MeshCore board files, touch screen and OLED interface, and source changes (`patch.py`) |
| `meshtastic-board/` | Meshtastic board files and source changes (`patch.py`) |
| `hardware_test/` | Wiring test |
| `docs/` | Wiring diagram and screenshots |
| `tools/` | Script that draws the wiring diagram |
| `licenses/` | Licences of the software used |

To use other pins, change them in `launcher/FindScreen.h`, `launcher/Joystick.h`, `launcher/launcher.ino`, `meshcore-board/platformio.ini`, `meshcore-board/TouchDua.h`, `meshtastic-board/platformio.ini` and `meshtastic-board/variant.h`.

## Versions and licences

| Software | Version | Licence |
|---|---|---|
| [Meshtastic firmware](https://github.com/meshtastic/firmware) | 2.7.26, commit `54e0d8d0ab2ff56b3a9ce967e53f79e49af560fb` | GPL-3.0 |
| [MeshCore](https://github.com/meshcore-dev/MeshCore) | commit `0ec908371c9e3e6c9244edff323990cfcf794a88` | MIT |
| [LovyanGFX](https://github.com/lovyan03/LovyanGFX) | 1.2.21, commit `4e689dba65135c2d91b180dc0a27a3cedebcfb5e` | see `licenses/` |
| [LVGL](https://github.com/lvgl/lvgl) | 9.3.0 | MIT |
| OLED font from the [ThingPulse OLED library](https://github.com/ThingPulse/esp8266-oled-ssd1306) | converted for LovyanGFX | MIT |
| Arduino core for ESP32 | 3.3.12 for the menu | LGPL-2.1 |

`meshtastic.bin` is a changed version of Meshtastic, which is under the GPL-3.0. If you pass it on, pass on the source too: keep this whole package together, including `meshtastic-board/`, `launcher/`, `setup.sh` and `build.sh`.

This is a hobby project. It is not made or supported by the Meshtastic or MeshCore projects.

## What has been tested

- Installed and used on one board with the OLED, joystick and Ra-02.
- `install.py` was tested on a Mac, updating that board: both apps started and the settings and messages were kept. Its erase-and-start-fresh option and the Windows and Linux versions have not been tried yet.
- Building from source with `setup.sh` and `build.sh` was tested on a Mac from a fresh download.
- The touch screen version worked in the menu and both apps. It has not been tried again since the joystick and the new OLED pages were added.
- Message delivery between two radios has not been tested yet.
