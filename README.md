# Cyber Aquarium

[简体中文](README_CN.md) · [Wiring](docs/wiring.md) · [How it works](docs/engineering.md) · [Tests](tests/check.sh)

Tip the little screen over the big one. The lid opens on the low side, food spills into the water and the fish race for a bite. A quick flick sends more pellets flying. Switch to the net and you can take a fish home in the palm of your hand.

![Handheld feeder and tank side by side. The jar pours and the fish gather, eat and scatter.](docs/images/feeding.gif)

*Simulated inputs and display output. The handheld is shown upright so you can see the lid move. The four digits beside Tank are a test value.*

Two XIAO ESP32-C5 boards run the game. Each draws its own screen. They exchange gestures, feeding events and fish records directly over **5 GHz ESP-NOW**. The aquarium works without a router, account or phone.

## Parts

| Quantity | Part | Role |
| --- | --- | --- |
| 2 | [XIAO ESP32-C5](https://wiki.seeedstudio.com/xiao_esp32c5_getting_started/) with 8 MB flash, 8 MB PSRAM, dual-band antenna and USB data cable | One board per screen |
| 1 | 2.01″ TK020F1131_PB, 240 × 296, ST7789 + CST816D | Handheld touchscreen |
| 1 | LSM6DS3TR-C breakout with 3.3 V I²C | Mount rigidly to the handheld |
| 1 | 5″ TK050F5590 with ILI9806G, 854 × 480 landscape, 3.3 V adapter | Display-only tank, **8080 8-bit parallel** |
| 1 set | Regulated 3.3 V LCD supply sized for the module, breadboard and jumper wires | Shared ground with the tank board |

Before buying the big display, check the **bus mode**. Several versions use the same 40-pin header. On the adapter used here the mode table reads `000` for 8-bit operation. [Check the board and wire both devices](docs/wiring.md) with power disconnected. Attach both antennas before powering up.

## Build and flash

Use [ESP-IDF v6.1.1 for ESP32-C5](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32c5/get-started/index.html) in an activated terminal. Choose a checkout path without spaces. Both projects set the target to `esp32c5` and include the artwork.

```sh
git clone https://github.com/limengdu/Cyber-Aquarium.git
cd Cyber-Aquarium
idf.py --version
idf.py -C c5-feeder-pod build
idf.py -C c5-cyber-tank-5inch build
```

The first build creates a private `.aqua-pair` file in the repository root. **Build both devices from this same checkout.** Keep that file for future updates. A fresh checkout creates a separate group. The [pairing notes](docs/engineering.md#pairing-and-private-files) cover moving computers, rebuilding and recovery.

The defaults are country `CN` and channel `149`. Set the country and an available 5 GHz channel for your location on both boards before flashing. Use `idf.py -C c5-feeder-pod menuconfig` and `idf.py -C c5-cyber-tank-5inch menuconfig`, then open `Cyber Aquarium link`. Both devices must use the same channel. The firmware also offers channel 36.

Flashing replaces the selected board's firmware. Connect **just the handheld**, replace `POD_PORT` with its actual port and flash it.

```sh
idf.py -C c5-feeder-pod -p POD_PORT flash monitor
```

Exit the monitor with `Ctrl+]`. Connect **just the tank**, substitute its port and flash the second board.

```sh
idf.py -C c5-cyber-tank-5inch -p TANK_PORT flash monitor
```

## First swim

1. Power both boards. The handheld changes from `Searching` to `Tank` and a four-digit ID. The tank shows `Connected`. With several tanks in the same group, tap the ID to switch.
2. Tap `Motion`. Hold the small screen upright facing you during `HOLD UPRIGHT`. At `TILT RIGHT`, lower the right edge about 45° and hold still until `SAVED`. The calibration survives a restart.
3. Tap a tool along the bottom. Swiping left advances to the next tool. You can try the handheld on its own while it is searching.

| Tool | Gesture | Touch control |
| --- | --- | --- |
| Feed | Hold upright for half a second. Tilt about 52° to pour, then flick toward the opening for a bigger handful. Bring it upright to stop. | Tap the jar to drop three pellets. Tap a colored dot to switch food. |
| Air | Pump downward and stop. A firmer push makes more bubbles. | Tap the whale. |
| Clean | Tilt left and right to wipe. Tilt forward or back to change height. | Tap the row you want to clean. |
| Fish | Dip forward about 35°, aim at the ripples and lift upright. To return the catch, start upright and tilt about 60° for half a second. | Tap the net to catch or the bowl to release. |

Food is unlimited. While running, the tank loses one percentage point of oxygen and clarity every six minutes, down to 12% and 0% respectively. Fish and growth are saved locally. If power fails during a transfer, bring both original boards back online together.

## Troubleshooting

| Symptom | First check |
| --- | --- |
| Both screens work but show `Searching` | Verify the antennas, channel and common `.aqua-pair`. Build and flash both from the same folder. |
| The handheld shows `Touch` instead of `Motion` | Check power, ground, SDI → D6 and SCK → D7 on the IMU. The firmware retries detection every second. |
| Pellets fall the wrong way | Repeat the two-position calibration after fixing the sensor to the screen. |
| The LCD backlight glows but the tank is black | Check [bus mode, power and color bars](docs/wiring.md#first-picture). The serial log reports writes even if the panel never displays them. |

## Inside the project

[Handheld](c5-feeder-pod/) · [Tank](c5-cyber-tank-5inch/) · [Shared radio, storage and transfer code](aqua-proto/) · [Hardware-free tests](tests/) · [Third-party notices](THIRD_PARTY_NOTICES.md)

Run `sh tests/check.sh` on a host with Python 3, Clang, its sanitizers and zlib. See [engineering notes](docs/engineering.md) for the radio measurements, packet format, display timing and optional artwork tools.
