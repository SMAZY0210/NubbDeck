# NubbDeck by SMAZY

A desk controller with 14 keys, 4 knobs and a touch screen, and the Windows app that goes with it.

## Where things are

| Folder | What's in it |
|---|---|
| `pcb/` | The circuit board. Open `pcb/StreamdeckV2.kicad_pro` in KiCad. |
| `case/tilting-stand/` | The newer case (Nov 2026): a deck that tilts on a base. Made with FreeCAD. |
| `case/fixed-angle/` | The first case (Oct 2026): three parts, fixed 11° tilt. Made with CadQuery. |
| `firmware/` | The code that runs on the deck (ESP32-S3, PlatformIO). Open this folder in VS Code. |
| `pc-app/` | The Windows app (Python) and its installer |
| `design/` | Screen designs for the deck (`deck_ui`) and the PC app (`companion_ui`) |
| `TESTING_TODO.md` | What still has to be tried on the real hardware |

`firmware/`, `pc-app/` and `design/` are in Git. `pcb/` and `case/` are not, so back them up separately.

### In `pcb/`

| Folder | What's in it |
|---|---|
| (top) | The KiCad project. Keep these files together. |
| `StreamdeckV2.pretty/` | The project's own footprints. KiCad needs it here. |
| `fab/` | Files for ordering the board: Gerbers, parts list, positions, schematic PDF, 3D model |
| `routing/` | Autorouter files |
| `3d/` | An earlier 3D model of the board |
| `old/` | A backup zip, an old rule-check report, KiCad leftovers |
| `.history/` | KiCad's own backups (hidden) |

The KiCad files still have the project's old name, StreamdeckV2.

### In `firmware/`

| Folder | What's in it |
|---|---|
| `src/`, `include/` | The code |
| `sdcard/` | Files for the deck's SD card |
| `tools/` | Scripts for flashing the deck and making its fonts and icons |

## Commands (Command Prompt)

Compile the firmware:

```bat
cd /d F:\Projects\Streamdeck\firmware
"%USERPROFILE%\.platformio\penv\Scripts\pio.exe" run -e streamdeck
```

Put it on the deck (quit NubbDeck first; run this one in Git Bash):

```bash
bash /f/Projects/Streamdeck/firmware/tools/flash_usb.sh
```

Build the PC app, then its installer (`pc-app\dist\NubbDeck-Setup.exe`):

```bat
cd /d F:\Projects\Streamdeck\pc-app
.venv\Scripts\python.exe -m PyInstaller --noconfirm NubbDeck.spec
"%LOCALAPPDATA%\Programs\Inno Setup 6\ISCC.exe" installer.iss
```
