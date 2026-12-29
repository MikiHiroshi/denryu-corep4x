"""実機をリセットし、各場面の fps とレンダラーの使用量を約 1 分で記録する。

使い方: python tools/measure.py COM3   (pyserial が必要)
"""
import sys
import time

import serial

if len(sys.argv) < 2:
    sys.exit("usage: python tools/measure.py PORT [parts]")
PORT = sys.argv[1]
p = serial.Serial(PORT, 115200, timeout=0.2)
p.dtr = False
p.rts = True
time.sleep(0.2)
p.rts = False


def read(sec):
    global p
    end = time.time() + sec
    while time.time() < end:
        try:
            d = p.read(4096)
            if d:
                print(d.decode("utf-8", "replace"), end="", flush=True)
        except serial.SerialException:  # リセット直後は USB が一度切れる
            p.close()
            time.sleep(0.5)
            try:
                p = serial.Serial(PORT, 115200, timeout=0.2)
            except serial.SerialException:
                pass


read(8)
def send(line):
    p.write((line + "\n").encode())
    read(0.15)


if "parts" in sys.argv:
    # 時間を止め、描くものを 1 つずつ外して差を見る
    for s in (22, 33):
        send(f"seek {s}"), send("hold 1")
        for part in ("", "sky", "mirror", "sea", "dragon", "glow"):
            if part:
                send(f"{part} 0")
            send("stats"), read(2.0)
            print(f"\n##### {s} s, without: {part or '-'}", flush=True)
            send("stats")
            if part:
                send(f"{part} 1")
        send("hold 0")
else:
    for s in (8, 13, 19, 24, 31, 36, 41, 52):
        print(f"\n##### seek {s}", flush=True)
        send(f"seek {s}"), send("stats"), read(5.1), send("stats")
    # 1 周して最初へ戻るところと、タップの雷
    print("\n##### loop and tap", flush=True)
    send("seek 61"), read(5), send("tap 240 330"), read(2), send("stats")
