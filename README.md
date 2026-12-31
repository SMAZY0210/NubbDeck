# NubbDeck by SMAZY

A source-available desk controller, free for noncommercial use, inspired by the Stream Deck. It has 14 keys, 4 knobs and a 3.5 inch touch display, and comes with a companion app for Windows. Linux and macOS support is planned.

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

### In `pcb/`

| Folder | What's in it |
|---|---|
| (top) | The KiCad project. Keep these files together. |
| `StreamdeckV2.pretty/` | The project's own footprints. KiCad needs it here. |
| `fab/` | Files for ordering the board: Gerbers, parts list, positions, schematic PDF, 3D model |
| `routing/` | Autorouter files |
| `3d/` | An earlier 3D model of the board |
| `old/` | A backup zip and an old rule-check report |
| `.history/` | KiCad's own backups (hidden, not in Git) |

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

## License

Free for noncommercial use. `firmware/` and `pc-app/` are under PolyForm Noncommercial 1.0.0; `pcb/`, `case/` and
`design/` are under CC BY-NC-SA 4.0. See [LICENSE.md](LICENSE.md), also for the parts made by other people.
