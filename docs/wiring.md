# Wiring the two boards

[Project and flashing](../README.md) · [中文接线图](wiring_CN.md)

Disconnect power while wiring. Read the **D labels on each XIAO**. D6 on the handheld and D6 on the tank belong to different boards. [XIAO pin map](https://wiki.seeedstudio.com/xiao_esp32c5_getting_started/#pin-map)

## Handheld

Look at the rear of the 2.01″ screen with the two sockets on your right. Match the names on the cable. The upper connector carries the display signals, the lower one carries power and touch.

| Socket | Screen label | Handheld XIAO | GPIO |
| --- | --- | --- | --- |
| Upper | MOSI | D10 | 10 |
| Upper | DC | D0 | 1 |
| Upper | SCK | D8 | 8 |
| Upper | CS | D1 | 0 |
| Lower | GND | GND | Ground |
| Lower | 3V3 | 3V3 | Power |
| Lower | SCL | D5 | 24 |
| Lower | SDA | D4 | 23 |

The motion sensor has its own I²C connection, leaving the touch cable intact. These are the four wires used on the breakout with onboard pull-ups.

| LSM6DS3TR-C label | Handheld connection |
| --- | --- |
| SDI or SDA | D6, GPIO11 |
| SCK or SCL | D7, GPIO12 |
| VCC | Handheld 3.3 V rail |
| GND | Handheld ground rail |

For I²C, CS is high. With onboard pull-ups on CS and SDO, both can stay open. For a breakout with exposed, unbiased mode pins, tie CS to 3.3 V and SDO to GND for address `0x6A`, or SDO to 3.3 V for `0x6B`. The driver tries both. Check the breakout's schematic for pull-ups. [LSM6DS3TR-C datasheet](https://www.st.com/resource/en/datasheet/lsm6ds3tr-c.pdf)

![Upper and lower screen sockets at left, handheld XIAO in the middle and motion breakout at right](images/handheld-imu-wiring.png)

## Tank display mode

This build uses the 3.3 V TK050F5590 adapter with an ILI9806G set to **8080, 8 data bits**. Confirm the exact revision against the supplier's documentation. The 40-pin header alone is ambiguous. On the illustrated board read the straps top to bottom, IM2 through IM0. The 8-bit setting is `000`. The three links sit on the side marked `0`.

![Adapter mode table, 001 means 16 bits and 000 means 8 bits on this revision](images/display-mode.png)

The tested board arrived set to `001`. With power disconnected, moving just the IM0 zero-ohm link to the `0` position selected 8-bit mode. Verify the board's own table and continuity before powering it up. A native RGB panel needs a different driver.

## Tank signal wires

View the back of the display with GND at the top left and 3V3 at the top right. D00 through D07 are labels on the **LCD**. The matching D0 through D7 are labels on the **tank XIAO**.

| LCD marking | Column | Tank XIAO | GPIO |
| --- | --- | --- | --- |
| D00 | Right, beside RST | D0 | 1 |
| D01 | Left | D1 | 0 |
| D02 | Right | D2 | 25 |
| D03 | Left | D3 | 7 |
| D04 | Right | D4 | 23 |
| D05 | Left | D5 | 24 |
| D06 | Right | D6 | 11 |
| D07 | Left, beside D08 | D7 | 12 |
| WR | Left, beside RD | D8 | 8 |
| RS | Right, beside CS | D9 | 9 |
| RST | Left, beside D00 | D10 | 10 |

![Rear header, GND and 3V3 at the top. Colored traces map the LCD labels to the tank XIAO.](images/wiring.png)

## Tank power

Power the tank XIAO over USB. Use two isolated breadboard rails for the LCD supply. Check continuity along each rail, especially across the middle of a split breadboard. Each wire gets its own hole.

| Connection | Destination |
| --- | --- |
| Regulated LCD supply positive | 3.3 V rail |
| LCD 3V3 | 3.3 V rail |
| LCD BL | 3.3 V rail, backlight enabled |
| LCD RD | 3.3 V rail, write-only bus |
| LCD supply negative | Ground rail |
| Tank XIAO GND | Ground rail |
| LCD GND, top left | Ground rail |
| LCD CS beside RS | Ground rail, display selected |
| Tank XIAO 3V3 and 5V | Leave open with the separate LCD supply |
| LCD 5V, bottom left | Leave open on the 3.3 V backlight version |

![Separate 3.3 V and ground rails with one jumper per connection](images/rails.png)

Check the backlight supply on your adapter. The TK050F5590 V1.2 schematic selects 3.3 V with R10 alone. Only the documented separate 5 V backlight variant with R9 alone uses the dedicated bottom-left 5V input and a shared ground. In either configuration 3V3, BL, RD and all GPIO signals stay at 3.3 V.

Touch pins INT, MISO, MOSI, T_CS, TSCK and SCK are unused at the tank. CS and T_CS are separate. D08 through D23 and the RGB timing inputs VSYNC, HSYNC, PCLK and DE take no XIAO pins. Keep the adapter's factory biasing or terminate exposed unused inputs per its schematic.

## First picture

After [flashing the tank](../README.md#build-and-flash), look for swimming fish and moving bubbles. A faint backlight confirms very little about the data bus. Check the supply, common ground and the three mode straps, then verify every data wire in order, especially D00 next to RST.

For a display-only check, run `idf.py -C c5-cyber-tank-5inch menuconfig`, open `Cyber Aquarium 5-inch tank`, enable `Show color bars at boot` and flash the tank. Color bars should appear for two seconds before the aquarium. Restore the default setting for normal startup. The same menu offers landscape orientation `0x60` or `0xA0` for a 180° turn.
