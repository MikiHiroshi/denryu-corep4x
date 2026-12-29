"""PC プレビュー。zig の C++ コンパイラでビルドし、画面を PNG に書き出す。

使い方: python tools/preview.py -t 20 out.png   (引数は host/main.cpp を参照。pip install ziglang が必要)
環境変数 SHAPOGFX_PATH に ShapoGFX (v1.32.0) の場所を指定する。
"""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
if "SHAPOGFX_PATH" not in os.environ:
    sys.exit("SHAPOGFX_PATH is not set (path of a shapo-gfx v1.32.0 clone)")
LIB = Path(os.environ["SHAPOGFX_PATH"])
OUT = ROOT / "build_host"
CXX = [sys.executable, "-m", "ziglang", "c++"]
# sdkconfig.defaults と同じ機能の組み合わせにする
FLAGS = ["-std=c++17", "-O2", "-Wall", "-Wextra", "-DSCREEN_W=480", "-DSCREEN_H=480",
         "-DSHAPOGFX_FORMAT_GRAY1=0", "-DSHAPOGFX_FORMAT_RGB444=0",
         "-DSHAPOGFX3D_SHADER=1", "-DSHAPOGFX3D_GOURAUD_STEP=4",
         f"-I{ROOT / 'app'}", f"-I{LIB / 'include'}", f"-I{LIB / 'src'}"]


def build(src):
    """変更があったファイルだけをコンパイルする"""
    obj = OUT / (src.parent.name + "_" + src.stem + ".o")
    headers = list((ROOT / "app").rglob("*.hpp")) if LIB not in src.parents else []
    newest = max(p.stat().st_mtime for p in [src, *headers])
    if obj.exists() and obj.stat().st_mtime > newest:
        return obj, ""
    r = subprocess.run([*CXX, *FLAGS, "-c", str(src), "-o", str(obj)], capture_output=True, text=True)
    if r.returncode:
        obj.unlink(missing_ok=True)
    return (obj if r.returncode == 0 else None), r.stderr


OUT.mkdir(exist_ok=True)
sources = [*LIB.glob("src/**/*.cpp"), *(ROOT / "app").glob("*.cpp"), ROOT / "host" / "main.cpp"]
with ThreadPoolExecutor(6) as pool:
    results = list(pool.map(build, sources))
for _, log in results:
    if log:
        print(log[:6000], file=sys.stderr)
if any(o is None for o, _ in results):
    sys.exit(1)
exe = OUT / "preview.exe"
r = subprocess.run([*CXX, "-O2", *[str(o) for o, _ in results], "-o", str(exe)], capture_output=True, text=True)
if r.returncode:
    sys.exit(r.stderr[:4000])
sys.exit(subprocess.run([str(exe), *sys.argv[1:]]).returncode)
