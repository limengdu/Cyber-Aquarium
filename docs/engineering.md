# How the two screens stay in sync

[Build and play](../README.md) · [Wiring](wiring.md) · [ESP-NOW in ESP-IDF v6.1.1](https://docs.espressif.com/projects/esp-idf/en/v6.1.1/esp32c5/api-reference/network/esp_now.html)

## Pairing and private files

When CMake configures either project, [pair.py](../aqua-proto/pair.py) creates a random 32-byte seed in `.aqua-pair` at the checkout root, or reuses the existing seed. From this seed it derives a group ID and the two ESP-NOW keys. The generated `aqua_pair.h` lives in the build directory. Both boards in a group need the same seed and channel.

| Situation | Procedure |
| --- | --- |
| Update one board | Use the checkout that built the pair. Keep its seed and partition layout. |
| Move to a new development machine | Transfer `.aqua-pair` privately into the new checkout root before building. If you have already built there, run `idf.py -C c5-feeder-pod reconfigure` and `idf.py -C c5-cyber-tank-5inch reconfigure` after restoring it. Rebuild before flashing. |
| Start a separate group or replace a lost seed | Build and flash both devices from one fresh checkout. Keep existing game saves by using the same partition layout and normal `flash`. |
| Add a tank | Build its firmware in the same checkout and use the handheld's tank selector. |
| Interrupted fish transfer | Power both original peers on together and allow the pending transfer to finish before changing groups. |

The [radio component](../aqua-proto/aqua_radio.c) broadcasts discovery beacons about twice a second. They reveal a group ID, board role and channel to nearby receivers. Radio headers also identify devices. Game messages use encrypted unicast between group peers. Each member shares the group's key material.

A paired firmware image contains the derived keys. Keep the seed, generated headers, build outputs, firmware images and flash dumps private. The handheld shows part of its target's address. Flash saves include fish records and peer addresses, and serial output can include device details. Use simulated previews for public examples. [Git exclusions](../.gitignore) cover the default local build and pairing files.

## Radio measurements

A separate bench experiment used two stationary ESP32-C5 boards, a 20 MHz channel, a 6 Mbps radio rate and one 32-byte test reading every 20 ms. Each band ran three times with 500 readings per run. The latency columns show the median of the three per-run percentiles.

| Band and channel | Replies received | Median round trip | 99th percentile |
| --- | ---: | ---: | ---: |
| 2.4 GHz, 6 | 1,500 / 1,500 | 3.34 ms | 29.82 ms |
| 5 GHz, 36 | 1,500 / 1,500 | 0.94 ms | 11.92 ms |

These times describe radio round trips at one desk. The aquarium defaults to channel 149 and requests 24 Mbps for peer traffic. The time from a wrist movement to a visible splash also includes motion sampling, simulation and LCD refresh.

## What travels over the air

The [packet layout](../aqua-proto/include/aqua.h) includes a 14-byte application header. Sizes below include that header and exclude lower-level radio framing.

| Message | Bytes | Behavior |
| --- | ---: | --- |
| `POSE` | 28 | The handheld aims for a new pose every 16.7 ms. The tank discards stale poses. |
| `TOSS` | 26 | The handheld sends a batch three times at least 25 ms apart with a shared action ID. The tank filters successive duplicates per sender. |
| `FISH_OFFER` | 780 | The full 758-byte record plus an 8-byte transfer ID fits in one ESP-NOW v2 message. Confirmation messages follow separately. |

The [handoff](../aqua-proto/aqua_transfer.c) persists a pending copy on the receiving device. Once the receiver signals that it is ready, the sender records the removal and requests a commit. The receiver adds the fish, saves a receipt and acknowledges. A repeated commit can then be acknowledged without adding a second fish. [The recovery test](../tests/transfer.c) drops the final reply and restarts a simulated receiver.

## Display and motion

At 854 × 480 in RGB565, a full tank frame is 819,840 bytes. The [renderer](../c5-cyber-tank-5inch/main/tank_frame.c) tracks both previous and current positions, merges nearby changes and redraws them through a 12-row buffer. The [driver](../c5-cyber-tank-5inch/main/panel_500.c) uses the ESP32-C5 dedicated GPIO bundle for eight data lines. Its write timing assumes the supplied 240 MHz CPU setting.

The reference display ran at about 11 fps. For another board, divide 61,000 by the milliseconds in the `61 frames in` startup log. The result includes the first full refresh. The animation in the README is a simulation.

The [jar simulation](../c5-feeder-pod/main/feed_jar.c) separates the gravity estimate from short accelerations. After the jar is upright, a tilt of about 52° opens it. On the return stroke it closes near 42°. The difference keeps it steady when a hand wobbles near the opening angle. In the host test a steady three-second pour at 64° yielded 11 pellets. Ten gentle flicks gave 29 and ten fast flicks gave 75.

## Tests and artwork

From the repository root, run the following on a host with Python 3, Clang, AddressSanitizer, UndefinedBehaviorSanitizer and zlib. The tests were exercised on macOS.

```sh
sh tests/check.sh
```

The script tests concurrent pairing in temporary directories, transfer recovery, gesture recognition and the handheld preview. The tank test checks feeding, water quality and the net, then compares partial refreshes with a full redraw. It prints the output paths for the captured raw frames. These tests simulate hardware inputs. Verify the physical wiring, antennas and display timing on the actual devices.

The supplied art is ready to compile. To change it, edit the Swift sources and regenerate on macOS with Swift and Python 3.

```sh
(cd c5-feeder-pod && swift art/reef.swift)
(cd c5-cyber-tank-5inch && python3 art/bake.py)
```

Keep `reef.bin` with `reef_art.h` and `lagoon.pack` with `lagoon_art.h`. The binary files hold graphics. Check the final image size after an art change. The handheld has about 18 KiB left in its 1,500 KiB application partition in the reference ESP-IDF v6.1.1 build.
