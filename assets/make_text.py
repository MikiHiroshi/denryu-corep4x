"""題字と章題を筆文字フォント Yuji Boku で描き、ARGB4444 の C++ ヘッダにする。

使い方: python assets/make_text.py YujiBoku-Regular.ttf   (Pillow が必要)
フォント (SIL Open Font License 1.1): https://github.com/google/fonts/tree/main/ofl/yujiboku
"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

FONT = sys.argv[1] if len(sys.argv) > 1 else "YujiBoku-Regular.ttf"
OUT = Path(__file__).resolve().parent.parent / "app" / "gen" / "text_images.hpp"


def vertical(text, size, gap=1.0):
    """縦書きの文字列を、余白を切り詰めた 8 bit の画像にする"""
    font = ImageFont.truetype(FONT, size)
    step = int(size * gap)
    img = Image.new("L", (size * 2, step * len(text) + size), 0)
    draw = ImageDraw.Draw(img)
    for i, c in enumerate(text):
        draw.text((size, size // 2 + step * i + size // 4), c, 255, font=font, anchor="mm")
    return img.crop(img.getbbox())


def emit(name, img):
    w, h = img.size
    px = img.tobytes()
    vals = [f"0x{((v + 8) // 17) << 12 | 0xFFF:04X}" for v in px]
    rows = "\n".join("  " + ",".join(vals[i:i + 16]) + "," for i in range(0, len(vals), 16))
    return (f"static const uint16_t {name}_PIXELS[] = {{\n{rows}\n}};\n"
            f"static const shapoco::gfx2d::Texture {name} = "
            f"{{shapoco::gfx2d::PixelFormat::ARGB4444, {w}, {h}, {w * 2}, {name}_PIXELS}};\n")


parts = ["// assets/make_text.py が生成したファイル。手で編集しない。\n#pragma once\n"
         '#include "shapoco/gfx2d/graphics2d.hpp"\n']
parts.append(emit("TITLE", vertical("電龍", 168, 0.98)))
for i, t in enumerate(["覚醒", "疾走", "海鳴", "電影", "昇龍"]):
    parts.append(emit(f"CHAPTER{i}", vertical(t, 52, 1.05)))
OUT.write_text("\n".join(parts), encoding="utf-8", newline="\n")
print(OUT, OUT.stat().st_size)
