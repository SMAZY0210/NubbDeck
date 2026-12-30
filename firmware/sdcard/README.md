# SD card layout

Copy the contents of this folder to the root of a FAT32 microSD card.

```
/icons/48/<name>.icn   48 x 48 key and dashboard icons
/icons/32/<name>.icn   32 x 32 status icons (wifi, battery, ...)
/bg/<name>.icn         480 x 320 backgrounds (home.icn, monitor.icn, ...)
/sounds/               soundboard files (step 4)
```

- Names are lower case, without spaces: `cpu.icn`, `wifi_off.icn`.
- `.png` files with the same name also work, but they decode on the device, which takes longer at boot. Convert them with `tools/png2icon.py` instead:

```
pip install pillow
python tools/png2icon.py my_icons/*.png --size 48 --out sdcard/icons/48
python tools/png2icon.py my_icons/*.png --size 32 --out sdcard/icons/32
python tools/png2icon.py wallpaper.jpg --bg --out sdcard/bg --name home
```

- A missing icon shows a grey box with a cross instead, and the serial monitor prints which file it looked for.
- Backgrounds are darkened when loaded (`BG_DIM` in `include/app_config.h`), so you don't need to dim them yourself.

## Icons the step 3 test screen looks for

| File | Where |
|---|---|
| `icons/48/key01.icn` to `key14.icn` | The 14 key tiles |
| `icons/32/wifi.icn`, `battery.icn` | Top right |
| `icons/32/sd_ok.icn` (or `sd_missing.icn`) | Top left |
| `bg/home.icn` | Background |

Everything still runs with an empty card or no card. You'll just see fallback icons on a plain dark background.
