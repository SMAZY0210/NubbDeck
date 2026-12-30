# Builds the PC app as dist/StreamdeckV2/StreamdeckV2.exe. In Command Prompt, from this folder:
#   .venv\Scripts\python.exe -m PyInstaller --noconfirm StreamdeckV2.spec
import os
import sys

from PyInstaller.utils.hooks import collect_all, collect_submodules

sys.path.insert(0, SPECPATH)
from streamdeck_companion import logo

os.makedirs(workpath, exist_ok=True)
ICON = os.path.join(workpath, "StreamdeckV2.ico")
logo.save_ico(ICON, *logo.DEFAULT)

# Kept in the same places as in the source folder: the code finds them next to itself
datas = [("streamdeck_companion/ui", "streamdeck_companion/ui"), ("vendor/lhm", "vendor/lhm")]
binaries = []
hidden = collect_submodules("streamdeck_companion")
for package in ("pythonnet", "clr_loader"):   # these load parts of themselves by name (winrt brings its own hook)
    d, b, h = collect_all(package)
    datas += d
    binaries += b
    hidden += h

a = Analysis(["run.pyw"], pathex=[SPECPATH], binaries=binaries, datas=datas, hiddenimports=hidden, excludes=["tkinter"])
pyz = PYZ(a.pure)
exe = EXE(pyz, a.scripts, exclude_binaries=True, name="StreamdeckV2", icon=ICON, console=False, upx=False)
coll = COLLECT(exe, a.binaries, a.datas, name="StreamdeckV2", upx=False)
