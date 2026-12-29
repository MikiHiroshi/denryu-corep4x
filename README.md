# DENRYU 電龍

[日本語](README.ja.md)

A 64-second real-time 3D show for the M5Stack CoreP4X (ESP32-P4, 480x480).
An armored dragon rises from the sea under a red moon and chases an orb up into the sky.
Drawn with [ShapoGFX](https://github.com/shapoco/shapo-gfx).

![Nine scenes (PC preview)](previews/denryu_scenes.jpg)

> **Warning:** contains bright flashing lightning. Please do not watch if you are sensitive to flashing light.

- The dragon, clouds, moon and scales are all procedural. The only image data is the title lettering.
- The scales and the sea use custom shaders.
- About 13–19 fps on the device in every scene after the title.

| Input | Effect |
|---|---|
| Tilt | Moves the viewpoint |
| Tap | Calls lightning there |
| Drag | Orbits the camera |

## Try it (no build needed)

For the CoreP4X only: do not flash it to other boards. Python is required.

1. Download and unpack the zip from [Releases](https://github.com/MikiHiroshi/denryu-corep4x/releases).
2. Run `pip install esptool`.
3. **Back up the current firmware.** Flashing erases what is on the device.
   ```
   python -m esptool --chip esp32p4 -p PORT read_flash 0 0x1000000 backup.bin
   ```
4. Flash.
   ```
   python -m esptool --chip esp32p4 -p PORT write_flash 0x0 denryu-corep4x-v1.0.0.bin
   ```

Replace `PORT` with the port of your CoreP4X, such as `COM3` or `/dev/ttyACM0`.
To go back, run `write_flash 0x0 backup.bin`.
The backup may hold your Wi-Fi settings, so do not share it.

## Build

Checked with [ESP-IDF v5.5.7](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32p4/get-started/index.html) and ShapoGFX v1.32.0. It does not build in the Arduino IDE.

```
git clone -b v1.32.0 https://github.com/shapoco/shapo-gfx
git clone https://github.com/MikiHiroshi/denryu-corep4x
cd denryu-corep4x
```

In an ESP-IDF terminal, set `SHAPOGFX_PATH` to the absolute path of shapo-gfx, then build.

```
set SHAPOGFX_PATH=C:/path/to/shapo-gfx       (Windows command prompt)
export SHAPOGFX_PATH=/path/to/shapo-gfx      (Linux / macOS)
idf.py build
idf.py -p PORT flash monitor
```

You can also render frames on a PC without the board (checked on Windows).

```
pip install ziglang
python tools/preview.py -t 20 out.png
```

| Path | What |
|---|---|
| `app/show.cpp` | Timeline, cameras, lightning, sparks, text |
| `app/dragon.cpp` | Shape and motion of the dragon |
| `app/shaders.cpp` | Shaders for the scales, sea and sky |
| `app/sky.cpp` | Clouds and moon |
| `components/board/` | Display, touch, tilt sensor |
| `host/` | PC preview |

## License

[MIT License](LICENSE). `components/`, `main/` and `host/` are based on the starter of
[sgfx-examples](https://github.com/shapoco/sgfx-examples) (MIT License, Copyright (c) 2026 Shapoco).
The title lettering was drawn with [Yuji Boku](https://github.com/google/fonts/tree/main/ofl/yujiboku) (SIL Open Font License 1.1).

The code was made together with Claude (AI).
