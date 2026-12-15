# Third-party notices

## ILI9806G initialization data

[ili9806g_init.inc](c5-cyber-tank-5inch/main/ili9806g_init.inc) adapts the panel register sequence in `components/LCD_TK040F1510/LCD_TK040F1510.c` from the display supplier's `ESP32_LCD_TK050F5590_LVGL.zip` example. Cyber Aquarium uses a compact command table with explicit delays, a configurable landscape orientation and RGB565 pixel data.

Copyright 2021-2023 Espressif Systems (Shanghai) CO LTD. The adapted table is distributed under the [Apache License, Version 2.0](LICENSES/Apache-2.0.txt).

## Build tools

The two firmware projects use a separately installed [ESP-IDF](https://github.com/espressif/esp-idf/tree/v6.1.1). The host display test links against the system zlib. The optional artwork exporters use Swift and the macOS graphics frameworks. The artwork data can be built from the sources in each device's `art/` folder.
