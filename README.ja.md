# 電龍 DENRYU

[English](README.md)

M5Stack CoreP4X (ESP32-P4, 480x480) で動く、64 秒のリアルタイム 3D ショーです。
赤い月の海から装甲の龍が雷とともに現れ、宝珠を追って天へ昇ります。
描画には [ShapoGFX](https://github.com/shapoco/shapo-gfx) を使っています。

![9 場面(PC プレビュー)](previews/denryu_scenes.jpg)

> **注意:** 稲光で画面が明るく点滅します。光の点滅に敏感な方は見ないでください。

- 龍、雲、月、鱗はすべてプログラムで生成しています。画像データは題字と章題だけです。
- 鱗と海は独自シェーダーで描いています。
- 実機では、題字を除く各場面が約 13〜19 fps です。

| 操作 | 動き |
|---|---|
| 傾ける | 視点が動く |
| タップ | その方向に雷が落ちる |
| ドラッグ | 視点を回す |

## すぐに試す(ビルド不要)

CoreP4X 専用です。ほかのボードには書き込まないでください。Python が必要です。

1. [Releases](https://github.com/MikiHiroshi/denryu-corep4x/releases) から zip をダウンロードして展開します。
2. `pip install esptool` を実行します。
3. **元のファームウェアをバックアップします。** 書き込むと、今入っている内容は消えます。
   ```
   python -m esptool --chip esp32p4 -p PORT read_flash 0 0x1000000 backup.bin
   ```
4. 書き込みます。
   ```
   python -m esptool --chip esp32p4 -p PORT write_flash 0x0 denryu-corep4x-v1.0.0.bin
   ```

`PORT` は `COM3` や `/dev/ttyACM0` など、CoreP4X のポート名に置き換えてください。
元に戻すときは `write_flash 0x0 backup.bin` を実行します。
バックアップには Wi-Fi の設定などが含まれることがあるので、人に渡さないでください。

## ビルドする

[ESP-IDF v5.5.7](https://docs.espressif.com/projects/esp-idf/en/v5.5.7/esp32p4/get-started/index.html) と ShapoGFX v1.32.0 で確認しています。Arduino IDE ではビルドできません。

```
git clone -b v1.32.0 https://github.com/shapoco/shapo-gfx
git clone https://github.com/MikiHiroshi/denryu-corep4x
cd denryu-corep4x
```

ESP-IDF のターミナルで、`SHAPOGFX_PATH` に shapo-gfx の絶対パスを設定してからビルドします。

```
set SHAPOGFX_PATH=C:/path/to/shapo-gfx       (Windows のコマンドプロンプト)
export SHAPOGFX_PATH=/path/to/shapo-gfx      (Linux / macOS)
idf.py build
idf.py -p PORT flash monitor
```

PC だけで絵を確認することもできます(Windows で確認)。

```
pip install ziglang
python tools/preview.py -t 20 out.png
```

| パス | 内容 |
|---|---|
| `app/show.cpp` | 時間割、カメラ、雷、光の粒、文字 |
| `app/dragon.cpp` | 龍の形と泳ぎ |
| `app/shaders.cpp` | 鱗、海、空のシェーダー |
| `app/sky.cpp` | 雲と月の生成 |
| `components/board/` | 画面、タッチ、傾きセンサー |
| `host/` | PC プレビュー |

## ライセンス

[MIT License](LICENSE) です。`components/`、`main/`、`host/` は
[sgfx-examples](https://github.com/shapoco/sgfx-examples)(MIT License, Copyright (c) 2026 Shapoco)のスターターを元にしています。
題字は [Yuji Boku](https://github.com/google/fonts/tree/main/ofl/yujiboku)(SIL Open Font License 1.1)で描きました。

コードは Claude (AI) と一緒に作りました。
