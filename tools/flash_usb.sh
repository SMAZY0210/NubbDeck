#!/usr/bin/env bash
# Build and flash the deck over its native USB port (the one the firmware uses for serial).
#
#   bash tools/flash_usb.sh
#
# The firmware's TinyUSB stack can't be reset by esptool, so this asks it to reboot into the
# ROM bootloader (a baud-rate change to 1200), uploads there, then clears the force-download
# flag the ROM leaves set (RTC_CNTL_OPTION1), which otherwise keeps it in download mode.
cd "$(dirname "$0")/.."
PY="$USERPROFILE/.platformio/penv/Scripts/python.exe"
PIO="$USERPROFILE/.platformio/penv/Scripts/pio.exe"
ET="$USERPROFILE/.platformio/packages/tool-esptoolpy/esptool.py"
port() { "$PY" -c "from serial.tools import list_ports as l; print(next((p.device for p in l.comports() if p.vid==0x303A and p.serial_number and ((':' in p.serial_number) == ('$1'=='rom'))),''))" | tr -d '\r'; }
wait_port() { for i in $(seq 1 40); do P=$(port "$1"); [ -n "$P" ] && { echo "$P"; return 0; }; sleep 0.5; done; return 1; }
LOG="${TMPDIR:-/tmp}"
"$PIO" run -e streamdeck > "$LOG/streamdeck_build.log" 2>&1 || { grep -E "error" "$LOG/streamdeck_build.log" | head -20; echo "BUILD FAILED"; exit 1; }
grep -E "Flash:" "$LOG/streamdeck_build.log"
R=$(port rom)
if [ -z "$R" ]; then
  APP=$(port app); [ -z "$APP" ] && { echo "board not found on USB"; exit 1; }
  OUT=$("$PY" tools/usb_bootloader.py "$APP" 2>&1); R=$(echo "$OUT" | tr -d '\r' | sed -n 's/^ROM_PORT=//p')
  [ -z "$R" ] || [ "$R" = none ] && { echo "the deck didn't enter its bootloader"; exit 1; }
fi
"$PIO" run -e streamdeck -t upload --upload-port "$R" > "$LOG/streamdeck_upload.log" 2>&1; rc=$?
grep -E "Wrote .* at 0x00010000|fatal" "$LOG/streamdeck_upload.log" | tail -2; [ $rc -ne 0 ] && { echo "UPLOAD FAILED"; exit 1; }
R2=$(wait_port rom) || { echo "the bootloader port didn't come back"; exit 1; }
"$PY" "$ET" --chip esp32s3 --port "$R2" --before no_reset --after hard_reset write_mem 0x6000812C 0x0 0xFFFFFFFF 2>&1 | grep -E "Wrote|fatal"
A=$(wait_port app) && echo "app running on $A" || { echo "the app's port didn't appear"; exit 1; }
